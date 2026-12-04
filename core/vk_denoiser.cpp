#include "vk_denoiser.h"

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include "rnnoise.h"
}

namespace vk {

namespace {

// Frequencies (Hz) at which RNNoise's 32 band gains are defined. Between two
// points RNNoise interpolates linearly in Hz; we do the same.
constexpr float kBandHz[kNumBands] = {
    100,  200,  300,  400,  500,  600,  750,  900,  1050, 1200, 1400,
    1600, 1800, 2050, 2350, 2650, 3000, 3400, 3850, 4350, 4900, 5500,
    6200, 7000, 7850, 8800, 9900, 11150, 12550, 14100, 15850, 17800};

constexpr int kRnnFrame = 480; // RNNoise frame at 48 kHz

// Tuning constants (not exposed as parameters).
constexpr float kGuardLoDb       = 14.0f; // band SNR where the loudness guard starts to open
constexpr float kGuardHiDb       = 26.0f; // band SNR where the guard is fully open
constexpr float kVoicedCorr      = 0.55f; // pitch correlation that counts as voiced
constexpr float kUnvoicedCorr    = 0.40f;
constexpr float kVoiceProtectGain= 0.5f;  // min gain while clearly voiced & loud (-6 dB)
constexpr float kOnsetJump       = 2.8f;  // +9 dB jump over the 20 ms reference = transient
constexpr float kOnsetOverFloor  = 4.0f;  // and at least +12 dB above the noise floor
constexpr float kEventEndRatio   = 2.0f;  // event ends within +6 dB of pre-onset level
constexpr int   kBreathMinFrames = 5;     // 50 ms of breath-like frames before limiting
constexpr int   kBreathKeepFrames = 3;    // 30 ms before a breath is let through
constexpr int   kBreathMaxGapFrames = 150; // breaths are expected within 1.5 s of speech
constexpr float kBreathMaxCutDb  = 24.0f;
constexpr float kBreathCentroid  = 5000.0f;

inline float dbToLin(float db) { return std::pow(10.0f, db / 20.0f); }
inline float linToDb(float l)  { return 20.0f * std::log10(std::max(l, 1e-6f)); }
inline float tauCoef(double seconds, double fs) {
    return (float)std::exp(-1.0 / (seconds * fs));
}

inline float dot(const float* a, const float* b, int n) {
    float s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
    int i = 0;
    for (; i + 8 <= n; i += 8) {
        s0 += a[i] * b[i];         s1 += a[i + 1] * b[i + 1];
        s2 += a[i + 2] * b[i + 2]; s3 += a[i + 3] * b[i + 3];
        s4 += a[i + 4] * b[i + 4]; s5 += a[i + 5] * b[i + 5];
        s6 += a[i + 6] * b[i + 6]; s7 += a[i + 7] * b[i + 7];
    }
    for (; i < n; ++i) s0 += a[i] * b[i];
    return ((s0 + s1) + (s2 + s3)) + ((s4 + s5) + (s6 + s7));
}

// RBJ low-pass biquad (normalized, a0 = 1).
void lowpassBiquad(double fs, double fc, double q, float b[3], float a[2]) {
    const double w0 = 2.0 * M_PI * fc / fs;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double cw = std::cos(w0);
    const double a0 = 1.0 + alpha;
    b[0] = (float)((1.0 - cw) / 2.0 / a0);
    b[1] = (float)((1.0 - cw) / a0);
    b[2] = b[0];
    a[0] = (float)(-2.0 * cw / a0);
    a[1] = (float)((1.0 - alpha) / a0);
}

} // namespace

// ---------------------------------------------------------------------------

void Denoiser::FloorTracker::update(float levelDb, bool allowFastRise) {
    if (!init) {
        floorDb = meanDb = levelDb;
        varDb = 0.0f;
        init = true;
        return;
    }
    meanDb += 0.1f * (levelDb - meanDb);
    const float d = levelDb - meanDb;
    varDb += 0.1f * (d * d - varDb);
    if (levelDb < floorDb) {
        floorDb += 0.5f * (levelDb - floorDb);
    } else {
        // Stationary, unvoiced input may be a new noise floor: adapt quickly
        // (15 dB/s). Otherwise creep up slowly (2 dB/s) so speech is not
        // mistaken for noise.
        const float rise = (allowFastRise && std::sqrt(varDb) < 3.0f) ? 0.15f : 0.02f;
        floorDb = std::min(levelDb, floorDb + rise);
    }
}

Denoiser::Denoiser() {
    frame48k_.assign(kRnnFrame, 0.0f);
}

Denoiser::~Denoiser() {
    if (rnn_) rnnoise_destroy(rnn_);
}

namespace {
double validRate(double sr) { return (std::isfinite(sr) && sr >= 8000.0 && sr <= 768000.0) ? sr : 48000.0; }
} // namespace

int Denoiser::lowLatencySamples(double sampleRate) { return (int)std::lround(0.005 * validRate(sampleRate)); }

void Denoiser::prepare(double sampleRate, int /*maxBlockSize*/, int numChannels) {
    fs_ = validRate(sampleRate);
    numCh_ = std::max(1, numChannels);

    // FIR length ~10.7 ms regardless of sample rate (power of two).
    int n = 256;
    while (n < 512.0 * fs_ / 48000.0 - 1) n <<= 1;
    firLen_ = std::min(n, 4096);
    fftLen_ = firLen_ * 4;
    fft_.init(fftLen_);
    fftBuf_.assign(fftLen_, {0.0, 0.0});

    const int half = fftLen_ / 2;
    gridIdx_.resize(half + 1);
    gridFrac_.resize(half + 1);
    for (int k = 0; k <= half; ++k) {
        const float f = (float)(k * fs_ / fftLen_);
        int idx = 0;
        float frac = 0.0f;
        if (f <= kBandHz[0]) {
            idx = 0; frac = 0.0f;
        } else if (f >= kBandHz[kNumBands - 1]) {
            idx = kNumBands - 2; frac = 1.0f;
        } else {
            while (idx < kNumBands - 2 && f >= kBandHz[idx + 1]) ++idx;
            frac = (f - kBandHz[idx]) / (kBandHz[idx + 1] - kBandHz[idx]);
        }
        gridIdx_[k] = idx;
        gridFrac_[k] = frac;
    }

    coefA_.assign(firLen_, 0.0f);
    coefB_.assign(firLen_, 0.0f);
    hist_.assign(numCh_, std::vector<float>(2 * firLen_, 0.0f));

    maxLookahead_ = lowLatencySamples(fs_);
    delay_.assign(numCh_, std::vector<float>(maxLookahead_ + 1, 0.0f));

    if (rnn_) rnnoise_destroy(rnn_);
    rnn_ = rnnoise_create(nullptr);

    // Analysis resampler to 48 kHz.
    rsBypass_ = std::abs(fs_ - 48000.0) < 0.5;
    rsStep_ = fs_ / 48000.0;
    aaOn_ = fs_ > 48000.5;
    if (aaOn_) {
        lowpassBiquad(fs_, 20000.0, 0.5412, aaB_[0], aaA_[0]);
        lowpassBiquad(fs_, 20000.0, 1.3066, aaB_[1], aaA_[1]);
    }

    cFastRel_   = tauCoef(0.005, fs_);
    cRef_       = tauCoef(0.020, fs_);
    cFloorRise_ = (float)std::pow(10.0, 6.0 / 20.0 / fs_); // 6 dB/s
    cOpenAtk_   = tauCoef(0.0003, fs_);
    cOpenRel_   = tauCoef(0.060, fs_);
    cClickAtk_  = tauCoef(0.0005, fs_);
    cClickRel_  = tauCoef(0.020, fs_);
    cBreathAtk_ = tauCoef(0.030, fs_);
    cBreathRel_ = tauCoef(0.080, fs_);
    cMix_       = tauCoef(0.010, fs_);
    classifyLen_ = std::max(1, (int)std::lround(0.003 * fs_));
    clickMaxLen_ = (int)std::lround(0.060 * fs_);
    loudMaxLen_  = (int)std::lround(0.400 * fs_);
    xfadeStep_   = (float)(1.0 / (0.005 * fs_));
    switchStep_  = (float)(1.0 / (0.003 * fs_));

    setParams(params_);
    reset();
    lookahead_ = lookTarget_;
    switchGain_ = 1.0f;
}

void Denoiser::reset() {
    if (rnn_) rnnoise_init(rnn_, nullptr);
    frameFill_ = 0;
    rsFrac_ = 0.0;
    std::memset(rsHist_, 0, sizeof(rsHist_));
    std::memset(aaState_, 0, sizeof(aaState_));

    for (int b = 0; b < kNumBands; ++b) {
        rnnGain_[b] = bandTarget_[b] = bandSmooth_[b] = 1.0f;
        bandPow_[b] = 0.0f;
        bandFloor_[b] = FloorTracker{};
    }
    fullFloor_ = FloorTracker{};
    vad_ = voicing_ = 0.0f;
    framesSinceVoiced_ = 1000;
    haveSpeechLevel_ = false;
    speechLevelDb_ = 0.0f;
    breathFrames_ = 0;
    breathTarget_ = breathGain_ = 1.0f;

    std::fill(coefA_.begin(), coefA_.end(), 0.0f);
    std::fill(coefB_.begin(), coefB_.end(), 0.0f);
    coefA_[firLen_ - 1] = 1.0f; // identity (time-reversed delta)
    coefB_[firLen_ - 1] = 1.0f;
    for (auto& h : hist_) std::fill(h.begin(), h.end(), 0.0f);
    histPos_ = 0;
    xfade_ = 1.0f;
    designPending_ = false;

    for (auto& d : delay_) std::fill(d.begin(), d.end(), 0.0f);
    delayPos_ = 0;

    trState_ = TransientState::Idle;
    envFast_ = envRef_ = 0.0f;
    floorAmp_ = 1e-4f;
    onsetRef_ = trPeak_ = 0.0f;
    trCount_ = 0;
    openTarget_ = open_ = 0.0f;
    clickTarget_ = clickGain_ = 1.0f;
    inPeak_ = outPeak_ = 0.0f;
    mixS_ = params_.mix;
    snapMix_ = true;
}

void Denoiser::setParams(const Params& p) {
    params_ = p;
    params_.mix = std::clamp(p.mix, 0.0f, 1.0f);
    params_.reductionDb = std::clamp(p.reductionDb, 0.0f, 80.0f);
    params_.clickReductionDb = std::clamp(p.clickReductionDb, 0.0f, 40.0f);
    lookTarget_ = p.lowLatencyMode ? maxLookahead_ : 0;
}

int Denoiser::getLatencySamples() const { return lookTarget_; }

// ---------------------------------------------------------------------------
// Frame-rate analysis (every 10 ms of 48 kHz audio)

void Denoiser::onAnalysisFrame(const float* frame) {
    float g[kNumBands], E[kNumBands], vad = 0.0f, pc = 0.0f;
    const int silence = rnnoise_analyze_frame(rnn_, g, E, &vad, &pc, frame);
    if (silence) {
        vad_ = 0.0f;
        breathFrames_ = 0;
        breathTarget_ = 1.0f;
        meters_.vad.store(0.0f, std::memory_order_relaxed); // UI must not freeze on the last value
        return;
    }
    vad_ = vad;
    voicing_ = pc;

    float fullE = 0.0f, centroidNum = 0.0f;
    for (int b = 0; b < kNumBands; ++b) {
        fullE += E[b];
        centroidNum += E[b] * kBandHz[b];
    }
    const float fullDb = 10.0f * std::log10(fullE + 1e-3f);
    const float centroid = centroidNum / (fullE + 1e-9f);
    const bool unvoiced = pc < kUnvoicedCorr;

    fullFloor_.update(fullDb, unvoiced);
    const bool voiced = pc > kVoicedCorr && fullDb > fullFloor_.floorDb + 10.0f;

    // Voicing / speech level.
    if (voiced) {
        framesSinceVoiced_ = 0;
        if (!haveSpeechLevel_) { speechLevelDb_ = fullDb; haveSpeechLevel_ = true; }
        else speechLevelDb_ += 0.02f * (fullDb - speechLevelDb_);
    } else if (framesSinceVoiced_ < 1000) {
        ++framesSinceVoiced_;
    }

    // Breath: unvoiced, noise-like, not too bright, shortly after speech.
    // Breaths are *kept* (the network would remove them as noise) and, if
    // enabled, held below speech level by breathLevelDb.
    const bool breathLike = haveSpeechLevel_ && unvoiced && fullDb > fullFloor_.floorDb + 6.0f &&
                            centroid < kBreathCentroid && framesSinceVoiced_ >= 3 &&
                            framesSinceVoiced_ <= kBreathMaxGapFrames && trState_ == TransientState::Idle;
    breathFrames_ = breathLike ? breathFrames_ + 1 : 0;
    const bool breathKeep = breathFrames_ >= kBreathKeepFrames;
    if (params_.breathControl && breathFrames_ >= kBreathMinFrames) {
        const float ceiling = speechLevelDb_ - params_.breathLevelDb;
        const float excess = fullDb - ceiling;
        breathTarget_ = excess > 0.0f ? dbToLin(-std::min(excess, kBreathMaxCutDb)) : 1.0f;
    } else {
        breathTarget_ = 1.0f;
    }

    const float floorLin = dbToLin(-params_.reductionDb);
    const float voiceMin = (voiced && fullDb > fullFloor_.floorDb + 15.0f) ? kVoiceProtectGain : 0.0f;
    const float relCoef = 0.8187f; // exp(-10 ms / 50 ms)

    for (int b = 0; b < kNumBands; ++b) {
                FloorTracker& ft = bandFloor_[b];
        // Smooth band level (power EMA, ~30 ms) before floor tracking so
        // random noise peaks do not look like signal.
        bandPow_[b] = 0.6f * bandPow_[b] + 0.4f * E[b];
        const float smoothDb = 10.0f * std::log10(bandPow_[b] + 1e-3f);
        ft.update(smoothDb, unvoiced);

        // Loudness guard: whatever is far above the steady noise floor is
        // signal (shouts, claps, high notes) and passes regardless of what
        // the network thinks.
        const float snr = smoothDb - ft.floorDb;
        const float guard = std::clamp((snr - kGuardLoDb) / (kGuardHiDb - kGuardLoDb), 0.0f, 1.0f);

        rnnGain_[b] = g[b];
        float t = std::max({g[b], guard, voiceMin, breathKeep ? 1.0f : 0.0f});
        bandTarget_[b] = std::max(t, floorLin);
    }

    // Tone keeper. RNNoise (and the per-band SNR guard) cut the weak upper
    // bands of a voice harder than its body, which tilts the voice dark and
    // muffled. Let the bands above the body follow the body's opening, at most
    // airTiltDb (reached at 8 kHz) below it. In pauses the body is closed too,
    // so noise there is still removed in full.
    {
        float bodyDb = 0.0f;
        int nBody = 0;
        for (int b = 0; b < kNumBands; ++b)
            if (kBandHz[b] >= 300.0f && kBandHz[b] <= 3400.0f) { bodyDb += linToDb(bandTarget_[b]); ++nBody; }
        bodyDb /= (float)std::max(nBody, 1);
        for (int b = 0; b < kNumBands; ++b) {
            if (kBandHz[b] <= 3400.0f) continue;
            const float ramp = std::clamp((kBandHz[b] - 3400.0f) / (8000.0f - 3400.0f), 0.0f, 1.0f);
            const float limit = dbToLin(bodyDb - params_.airTiltDb * ramp);
            bandTarget_[b] = std::max(bandTarget_[b], std::min(limit, 1.0f));
        }
    }

    for (int b = 0; b < kNumBands; ++b) {
        const float t = bandTarget_[b];
        if (t > bandSmooth_[b]) bandSmooth_[b] = t;
        else bandSmooth_[b] = t + (bandSmooth_[b] - t) * relCoef;
    }

    // Meters.
    float red = 0.0f;
    for (int b = 0; b < kNumBands; ++b) {
        meters_.bandGain[b].store(bandSmooth_[b], std::memory_order_relaxed);
        red += -linToDb(bandSmooth_[b]);
    }
    meters_.noiseReductionDb.store(red / kNumBands, std::memory_order_relaxed);
    meters_.vad.store(vad_, std::memory_order_relaxed);
    meters_.voicing.store(voicing_, std::memory_order_relaxed);

    designPending_ = true;
    if (xfade_ >= 1.0f) designFilter();
}

// Minimum-phase FIR from the band gains (homomorphic / real-cepstrum method).
void Denoiser::designFilter() {
    designPending_ = false;
    const int M = fftLen_, half = M / 2, N = firLen_;
    auto& buf = fftBuf_;

    for (int k = 0; k <= half; ++k) {
        const int i = gridIdx_[k];
        const float f = gridFrac_[k];
        const float gk = (1.0f - f) * bandSmooth_[i] + f * bandSmooth_[i + 1];
        const double lm = std::log(std::max(gk, 1e-4f));
        buf[k] = {lm, 0.0};
        if (k > 0 && k < half) buf[M - k] = {lm, 0.0};
    }
    fft_.transform(buf.data(), true);           // -> real cepstrum (x M)
    const double inv = 1.0 / M;
    buf[0] *= inv;
    for (int n = 1; n < half; ++n) buf[n] *= 2.0 * inv;
    buf[half] *= inv;
    for (int n = half + 1; n < M; ++n) buf[n] = {0.0, 0.0};
    fft_.transform(buf.data(), false);          // -> log spectrum of min-phase filter
    for (int k = 0; k < M; ++k) buf[k] = std::exp(buf[k]);
    fft_.transform(buf.data(), true);           // -> impulse response (x M)

    const int taper = N / 4;
    for (int n = 0; n < N; ++n) {
        double h = buf[n].real() * inv;
        if (n >= N - taper) {
            const double t = (double)(n - (N - taper)) / taper;
            h *= 0.5 * (1.0 + std::cos(M_PI * t));
        }
        coefB_[N - 1 - n] = (float)h;
    }
    xfade_ = 0.0f;
}

// ---------------------------------------------------------------------------

void Denoiser::process(float* const* ch, int numChannels, int numSamples) {
    numChannels = std::min(numChannels, numCh_);
    if (numChannels <= 0 || !rnn_) return;
    // A NaN / Inf from an upstream plug-in would otherwise poison the filter
    // history and the analysis state for good: replace it with silence.
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < numSamples; ++i)
            if (!std::isfinite(ch[c][i])) ch[c][i] = 0.0f;
    // VST3 hosts often deliver parameter values with the first process() call, after
    // prepare: take them as the starting point instead of fading from the old value
    // (bypass / mix would otherwise ramp for ~80 ms at every playback / render start).
    if (snapMix_ && numSamples > 0) { mixS_ = params_.mix; snapMix_ = false; }
    for (int i = 0; i < numSamples; ++i) processSample(numChannels, ch, i);

    meters_.inputDb.store(linToDb(inPeak_), std::memory_order_relaxed);
    meters_.outputDb.store(linToDb(outPeak_), std::memory_order_relaxed);
    meters_.clickGainDb.store(linToDb(clickGain_), std::memory_order_relaxed);
    meters_.breathGainDb.store(linToDb(breathGain_), std::memory_order_relaxed);
    meters_.transientOpen.store(open_, std::memory_order_relaxed);
    inPeak_ = outPeak_ = 0.0f;
}

void Denoiser::processSample(int numChannels, float* const* ch, int i) {
    // ---- mono detector input (not delayed)
    float m = 0.0f;
    for (int c = 0; c < numChannels; ++c) m += ch[c][i];
    // mono / stereo: plain average. Surround (OBS 2.1 .. 7.1): a voice usually
    // sits in only some channels, so scale by 1/sqrt(n) to keep its level.
    m *= numChannels <= 2 ? 1.0f / (float)numChannels : 1.0f / std::sqrt((float)numChannels);
    const float a = std::fabs(m);
    inPeak_ = std::max(inPeak_, a);

    // ---- analysis path: resample to 48 kHz, feed RNNoise in 480-sample frames
    auto push48 = [this](float v) {
        frame48k_[frameFill_++] = v * 32768.0f;
        if (frameFill_ == kRnnFrame) {
            frameFill_ = 0;
            onAnalysisFrame(frame48k_.data());
        }
    };
    if (rsBypass_) {
        push48(m);
    } else {
        float v = m;
        if (aaOn_) {
            for (int s = 0; s < 2; ++s) {
                const float y = aaB_[s][0] * v + aaState_[s][0];
                aaState_[s][0] = aaB_[s][1] * v - aaA_[s][0] * y + aaState_[s][1];
                aaState_[s][1] = aaB_[s][2] * v - aaA_[s][1] * y;
                v = y;
            }
        }
        rsHist_[0] = rsHist_[1]; rsHist_[1] = rsHist_[2]; rsHist_[2] = rsHist_[3]; rsHist_[3] = v;
        while (rsFrac_ < 1.0) {
            const float t = (float)rsFrac_;
            const float h0 = rsHist_[0], h1 = rsHist_[1], h2 = rsHist_[2], h3 = rsHist_[3];
            const float c1 = 0.5f * (h2 - h0);
            const float c2 = h0 - 2.5f * h1 + 2.0f * h2 - 0.5f * h3;
            const float c3 = 0.5f * (h3 - h0) + 1.5f * (h1 - h2);
            push48(((c3 * t + c2) * t + c1) * t + h1);
            rsFrac_ += rsStep_;
        }
        rsFrac_ -= 1.0;
    }

    // ---- transient detector (click vs. loud event), sample accurate
    const float refPrev = envRef_;
    envFast_ = std::max(a, envFast_ * cFastRel_);
    envRef_ += (1.0f - cRef_) * (envFast_ - envRef_);
    if (envRef_ < floorAmp_) floorAmp_ = std::max(envRef_, 1e-6f);
    else floorAmp_ *= cFloorRise_;

    const bool voicedRecent = framesSinceVoiced_ <= 5;
    switch (trState_) {
    case TransientState::Idle:
        if (envFast_ > kOnsetJump * refPrev && envFast_ > kOnsetOverFloor * floorAmp_ &&
            envFast_ > 1e-4f) {
            trState_ = TransientState::Classify;
            trCount_ = 0;
            trPeak_ = envFast_;
            onsetRef_ = std::max(refPrev, floorAmp_);
            openTarget_ = 1.0f;
        }
        break;
    case TransientState::Classify:
        trPeak_ = std::max(trPeak_, a);
        if (++trCount_ >= classifyLen_) {
            trCount_ = 0;
            if (linToDb(trPeak_) < params_.clickThresholdDb && params_.clickReductionDb > 0.0f) {
                trState_ = TransientState::Click;
                const float red = params_.clickReductionDb * (voicedRecent ? 0.5f : 1.0f);
                clickTarget_ = dbToLin(-red);
            } else {
                trState_ = TransientState::Loud;
            }
        }
        break;
    case TransientState::Click:
        ++trCount_;
        if (linToDb(a) >= params_.clickThresholdDb) {
            // Turned out to be loud (e.g. clap right after a key): let it through.
            trState_ = TransientState::Loud;
            clickTarget_ = 1.0f;
        } else if (envFast_ < kEventEndRatio * onsetRef_ || trCount_ > clickMaxLen_) {
            trState_ = TransientState::Idle;
            clickTarget_ = 1.0f;
            openTarget_ = 0.0f;
        }
        break;
    case TransientState::Loud:
        ++trCount_;
        if (envFast_ < kEventEndRatio * onsetRef_ || trCount_ > loudMaxLen_) {
            trState_ = TransientState::Idle;
            openTarget_ = 0.0f;
        }
        break;
    }

    open_ = openTarget_ + (open_ - openTarget_) * (openTarget_ > open_ ? cOpenAtk_ : cOpenRel_);
    clickGain_ = clickTarget_ + (clickGain_ - clickTarget_) * (clickTarget_ < clickGain_ ? cClickAtk_ : cClickRel_);
    breathGain_ = breathTarget_ + (breathGain_ - breathTarget_) * (breathTarget_ < breathGain_ ? cBreathAtk_ : cBreathRel_);

    // ---- audio path
    const int N = firLen_;
    const bool fading = xfade_ < 1.0f;
    const float post = clickGain_ * breathGain_;
    mixS_ = params_.mix + (mixS_ - params_.mix) * cMix_;
    const float mix = mixS_;
    const int dSize = maxLookahead_ + 1;
    // Latency mode switch: fade out (3 ms), change the delay, fade back in.
    // The delay line is always fed, so the new delay never plays stale audio.
    if (lookahead_ != lookTarget_) {
        switchGain_ -= switchStep_;
        if (switchGain_ <= 0.0f) { switchGain_ = 0.0f; lookahead_ = lookTarget_; }
    } else if (switchGain_ < 1.0f) {
        switchGain_ = std::min(1.0f, switchGain_ + switchStep_);
    }
    const float sw = switchGain_;
    for (int c = 0; c < numChannels; ++c) {
        float x = ch[c][i];
        {
            auto& d = delay_[c];
            d[delayPos_] = x;
            int r = delayPos_ - lookahead_;
            if (r < 0) r += dSize;
            x = d[r];
        }
        auto& h = hist_[c];
        h[histPos_] = x;
        h[histPos_ + N] = x;
        const float* base = &h[histPos_ + 1];
        float y = dot(coefA_.data(), base, N);
        if (fading) {
            const float yB = dot(coefB_.data(), base, N);
            y += xfade_ * (yB - y);
        }
        float wet = y + open_ * (x - y);
        wet *= post;
        const float out = (wet + (1.0f - mix) * (x - wet)) * sw;
        ch[c][i] = out;
        outPeak_ = std::max(outPeak_, std::fabs(out));
    }
    histPos_ = (histPos_ + 1 == N) ? 0 : histPos_ + 1;
    delayPos_ = (delayPos_ + 1 == dSize) ? 0 : delayPos_ + 1;

    if (fading) {
        xfade_ += xfadeStep_;
        if (xfade_ >= 1.0f) {
            xfade_ = 1.0f;
            std::swap(coefA_, coefB_);
            if (designPending_) designFilter();
        }
    }
}

} // namespace vk
