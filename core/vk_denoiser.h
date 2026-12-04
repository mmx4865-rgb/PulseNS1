// PulseNS1 — zero-latency, shout-safe voice denoiser built around RNNoise.
//
// Signal flow (per channel, linked gains):
//
//   in ─┬─[lookahead 0 / 5 ms]─┬─[min-phase FIR (RNNoise gains)]──┐
//       │                      └────────── dry ───────────────────┤ transient open (o)
//       │                                                         ├─ × click gain × breath gain
//       └─ mono ─▶ resample 48k ─▶ RNNoise analysis (no synthesis)│
//                                  + per-band SNR guard           │
//                                  + voicing / breath detector    │
//          fast envelope ─▶ transient detector (click vs. clap) ──┘
//
// RNNoise only *analyses*; audio never goes through its 10 ms frame buffer.
// The gains are rendered by a minimum-phase FIR that is redesigned every
// RNNoise frame and cross-faded, so the audio path has no algorithmic delay.
#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include "vk_fft.h"

struct DenoiseState;

namespace vk {

constexpr int kNumBands = 32;

struct Params {
    float reductionDb      = 30.0f;  // max noise attenuation, 0..60 dB
    float clickReductionDb = 8.0f;   // keyboard / mouse click attenuation, 0..24 dB
    float clickThresholdDb = -30.0f; // transients with peak below this (dBFS) count as clicks
    float breathLevelDb    = 12.0f;  // breaths are kept at least this far below speech level
    bool  breathControl    = true;
    float mix              = 1.0f;   // 0 = dry, 1 = fully processed
    bool  lowLatencyMode   = false;  // false: 0 ms. true: 5 ms look-ahead (better click handling)
    // Tone keeper: while speech keeps the voice body (300 Hz - 3.4 kHz) open,
    // bands above 3.4 kHz may be cut at most this much more than the body.
    // Stops the high-frequency tilt (dull / muffled voice). 0 = same as body.
    float airTiltDb        = 1.5f;
};

// Read-only values for a UI. Written by the audio thread, read anywhere.
struct Meters {
    std::atomic<float> vad{0.0f};             // RNNoise voice probability 0..1
    std::atomic<float> voicing{0.0f};         // pitch correlation 0..1
    std::atomic<float> noiseReductionDb{0.0f};// average band attenuation (positive dB)
    std::atomic<float> clickGainDb{0.0f};     // current click attenuation (<= 0)
    std::atomic<float> breathGainDb{0.0f};    // current breath attenuation (<= 0)
    std::atomic<float> transientOpen{0.0f};   // 0..1, transient pass-through amount
    std::atomic<float> inputDb{-120.0f};
    std::atomic<float> outputDb{-120.0f};
    std::atomic<float> bandGain[kNumBands];   // linear 0..1, for a spectrum display
    Meters() { for (auto& b : bandGain) b.store(1.0f); }
};

// Classification of the event the transient detector is tracking.
enum class TransientState { Idle, Classify, Click, Loud };

class Denoiser {
public:
    Denoiser();
    ~Denoiser();
    Denoiser(const Denoiser&) = delete;
    Denoiser& operator=(const Denoiser&) = delete;

    // Not real-time safe (allocates). Call before processing.
    void prepare(double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void setParams(const Params& p);   // real-time safe
    int  getLatencySamples() const;    // 0 in zero-latency mode
    // Latency of the low-latency (look-ahead) mode at a sample rate, without prepare().
    static int lowLatencySamples(double sampleRate);

    // In-place processing. numChannels <= value given to prepare().
    void process(float* const* channels, int numChannels, int numSamples);

    const Meters& meters() const { return meters_; }

    // Debug / test access.
    TransientState transientState() const { return trState_; }

private:
    struct FloorTracker {
        bool  init = false;
        float floorDb = 0.0f, meanDb = 0.0f, varDb = 0.0f;
        void  update(float levelDb, bool allowFastRise);
    };

    void onAnalysisFrame(const float* frame48k);
    void designFilter();
    void processSample(int numChannels, float* const* ch, int i);

    // --- configuration
    double fs_ = 48000.0;
    int    numCh_ = 1;
    Params params_;
    int    lookahead_ = 0;      // delay currently used by the audio path
    int    lookTarget_ = 0;     // delay asked for by the latency mode (reported to the host)
    int    maxLookahead_ = 0;
    float  switchGain_ = 1.0f;  // short fade out / in around a latency-mode switch
    float  switchStep_ = 0.0f;

    // --- RNNoise analysis
    DenoiseState* rnn_ = nullptr;
    std::vector<float> frame48k_;
    int    frameFill_ = 0;
    // resampler host-rate -> 48 kHz (only used for analysis)
    double rsStep_ = 1.0, rsFrac_ = 0.0;
    float  rsHist_[4] = {0, 0, 0, 0};
    bool   rsBypass_ = true;
    float  aaState_[2][2] = {{0, 0}, {0, 0}};
    float  aaB_[2][3] = {}, aaA_[2][2] = {};
    bool   aaOn_ = false;

    // --- per-band state (frame rate)
    float rnnGain_[kNumBands];
    float bandTarget_[kNumBands];
    float bandSmooth_[kNumBands];
    float bandPow_[kNumBands];
    FloorTracker bandFloor_[kNumBands];
    FloorTracker fullFloor_;
    float vad_ = 0.0f, voicing_ = 0.0f;
    int   framesSinceVoiced_ = 1000;
    float speechLevelDb_ = 0.0f;
    bool  haveSpeechLevel_ = false;
    int   breathFrames_ = 0;
    float breathTarget_ = 1.0f;

    // --- min-phase FIR
    int firLen_ = 512, fftLen_ = 2048;
    FFT fft_;
    std::vector<FFT::cpx> fftBuf_;
    std::vector<int>   gridIdx_;
    std::vector<float> gridFrac_;
    std::vector<float> coefA_, coefB_;      // time-reversed taps
    std::vector<std::vector<float>> hist_;  // per channel, 2*firLen_
    int   histPos_ = 0;
    float xfade_ = 1.0f, xfadeStep_ = 0.0f;
    bool  designPending_ = false;

    // --- look-ahead delay (per channel)
    std::vector<std::vector<float>> delay_;
    int delayPos_ = 0;

    // --- broadband transient detector (sample rate)
    TransientState trState_ = TransientState::Idle;
    float envFast_ = 0.0f, envRef_ = 0.0f, floorAmp_ = 1e-4f;
    float onsetRef_ = 0.0f, trPeak_ = 0.0f;
    int   trCount_ = 0;
    float openTarget_ = 0.0f, open_ = 0.0f;
    float clickTarget_ = 1.0f, clickGain_ = 1.0f;
    float breathGain_ = 1.0f;
    float mixS_ = 1.0f, cMix_ = 0.0f;
    bool  snapMix_ = true; // first block after prepare/reset: start at the current mix, no ramp
    // coefficients
    float cFastRel_ = 0, cRef_ = 0, cFloorRise_ = 0;
    float cOpenAtk_ = 0, cOpenRel_ = 0, cClickAtk_ = 0, cClickRel_ = 0;
    float cBreathAtk_ = 0, cBreathRel_ = 0;
    int   classifyLen_ = 0, clickMaxLen_ = 0, loudMaxLen_ = 0;

    // --- meters
    Meters meters_;
    float  inPeak_ = 0.0f, outPeak_ = 0.0f;
};

} // namespace vk
