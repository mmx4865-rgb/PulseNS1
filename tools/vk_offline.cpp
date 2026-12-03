// Offline test tool: run PulseNS1 (or plain RNNoise baselines) over a WAV file.
//
//   vk_offline [options] in.wav out.wav
//     --mode pulsens1|rnnoise|rnnoise-vad   (default pulsens1)
//     --reduction dB      max noise attenuation           (default 30)
//     --click-red dB      click attenuation               (default 8)
//     --click-thr dBFS    click/loud threshold            (default -30)
//     --breath dB         breath level below speech       (default 12)
//     --no-breath         disable breath control
//     --mix 0..1          dry/wet                         (default 1)
//     --low-latency       5 ms look-ahead mode
//     --block N           host block size to simulate     (default 256)
//     --vad-thr 0..1      rnnoise-vad: gate threshold     (default 0.6)
//     --grace ms          rnnoise-vad: hold time          (default 200)
//     --trace file.csv    pulsens1: per-block meter trace
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "vk_denoiser.h"
#include "wav_io.h"

extern "C" {
#include "rnnoise.h"
}

static int usage() {
    std::fprintf(stderr, "usage: vk_offline [options] in.wav out.wav (see source for options)\n");
    return 2;
}

// Plain RNNoise as an ordinary plugin would run it (mono, 48 kHz only).
static void runRnnoise(wav::Audio& a, bool vadGate, float vadThr, float graceMs) {
    const int F = rnnoise_get_frame_size();
    DenoiseState* st = rnnoise_create(nullptr);
    const size_t n = a.frames();
    std::vector<float> mono(n, 0.0f), out(n, 0.0f);
    for (auto& c : a.ch)
        for (size_t i = 0; i < n; ++i) mono[i] += c[i] / a.ch.size();
    const int graceFrames = (int)std::lround(graceMs / 10.0f);
    int hold = 0;
    std::vector<float> in(F), o(F);
    for (size_t pos = 0; pos + F <= n; pos += F) {
        for (int i = 0; i < F; ++i) in[i] = mono[pos + i] * 32768.0f;
        const float vad = rnnoise_process_frame(st, o.data(), in.data());
        if (vad >= vadThr) hold = graceFrames;
        const bool pass = !vadGate || vad >= vadThr || hold-- > 0;
        for (int i = 0; i < F; ++i) out[pos + i] = pass ? o[i] / 32768.0f : 0.0f;
    }
    rnnoise_destroy(st);
    for (auto& c : a.ch) c = out;
}

int main(int argc, char** argv) {
    std::string mode = "pulsens1", inPath, outPath, tracePath;
    vk::Params p;
    int block = 256;
    float vadThr = 0.6f, grace = 200.0f;
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : "0"; };
        if (s == "--mode") mode = next();
        else if (s == "--reduction") p.reductionDb = std::atof(next());
        else if (s == "--click-red") p.clickReductionDb = std::atof(next());
        else if (s == "--click-thr") p.clickThresholdDb = std::atof(next());
        else if (s == "--breath") p.breathLevelDb = std::atof(next());
        else if (s == "--no-breath") p.breathControl = false;
        else if (s == "--mix") p.mix = std::atof(next());
        else if (s == "--low-latency") p.lowLatencyMode = true;
        else if (s == "--block") block = std::max(1, std::atoi(next()));
        else if (s == "--air-tilt") p.airTiltDb = (float)std::atof(next());
        else if (s == "--vad-thr") vadThr = std::atof(next());
        else if (s == "--grace") grace = std::atof(next());
        else if (s == "--trace") tracePath = next();
        else if (inPath.empty()) inPath = s;
        else if (outPath.empty()) outPath = s;
        else return usage();
    }
    if (inPath.empty() || outPath.empty()) return usage();

    wav::Audio a;
    std::string err;
    if (!wav::read(inPath, a, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }

    const auto t0 = std::chrono::steady_clock::now();
    int latency = 0;
    if (mode == "rnnoise" || mode == "rnnoise-vad") {
        if (a.sampleRate != 48000) { std::fprintf(stderr, "rnnoise baseline needs 48 kHz input\n"); return 1; }
        runRnnoise(a, mode == "rnnoise-vad", vadThr, grace);
    } else {
        vk::Denoiser d;
        const int nch = (int)a.ch.size();
        d.prepare(a.sampleRate, block, nch);
        d.setParams(p);
        latency = d.getLatencySamples();
        FILE* tr = tracePath.empty() ? nullptr : std::fopen(tracePath.c_str(), "w");
        if (tr) std::fprintf(tr, "time,vad,voicing,noise_red_db,click_db,breath_db,open,in_db,out_db,state");
        if (tr) {
            for (int b = 0; b < vk::kNumBands; ++b) std::fprintf(tr, ",g%d", b);
            std::fprintf(tr, "\n");
        }
        std::vector<float*> ptrs(nch);
        const size_t n = a.frames();
        for (size_t pos = 0; pos < n; pos += block) {
            const int len = (int)std::min<size_t>(block, n - pos);
            for (int c = 0; c < nch; ++c) ptrs[c] = a.ch[c].data() + pos;
            d.process(ptrs.data(), nch, len);
            if (tr) {
                const auto& m = d.meters();
                std::fprintf(tr, "%.5f,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f,%.1f,%.1f,%d",
                             (double)pos / a.sampleRate, m.vad.load(), m.voicing.load(),
                             m.noiseReductionDb.load(), m.clickGainDb.load(), m.breathGainDb.load(),
                             m.transientOpen.load(), m.inputDb.load(), m.outputDb.load(),
                             (int)d.transientState());
                for (int b = 0; b < vk::kNumBands; ++b) std::fprintf(tr, ",%.4f", m.bandGain[b].load());
                std::fprintf(tr, "\n");
            }
        }
        if (tr) std::fclose(tr);
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double audioSecs = (double)a.frames() / a.sampleRate;
    std::fprintf(stderr, "mode=%s sr=%d ch=%zu len=%.2fs proc=%.3fs (%.1fx realtime) reported_latency=%d samples\n",
                 mode.c_str(), a.sampleRate, a.ch.size(), audioSecs, secs, audioSecs / secs, latency);
    if (!wav::writeFloat(outPath, a)) { std::fprintf(stderr, "cannot write %s\n", outPath.c_str()); return 1; }
    return 0;
}
