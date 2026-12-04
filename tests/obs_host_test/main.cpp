// StudioPulse host test.
// Loads a VST3 exactly the way StudioPulse / OBS obs-vst3 does (plugins/obs-vst3/VST3Plugin.cpp):
// PlugProvider setup, OBS bus scan + setBusArrangements(OBS layout), setupProcessing(realtime,
// 32-bit, maxBlock = 10 ms), activate main buses, setActive, setProcessing, then fixed 10 ms
// blocks with an IParameterChanges queue per block (GUI -> DSP transfer).
//
//   obs_host PLUGIN.vst3 probe            layouts (mono/stereo/5.1), latency, state, bypass, restart
//   obs_host PLUGIN.vst3 race [N]         UI-thread re-activation while the audio thread processes
//   obs_host PLUGIN.vst3 run [--layout mono|stereo|5.1] [--sr 48000] [--set "Name=normalized"]...
//            [--set-at SEC "Name=normalized"]... in.wav out.wav
#include <public.sdk/source/vst/hosting/hostclasses.h>
#include <public.sdk/source/vst/hosting/module.h>
#include <public.sdk/source/vst/hosting/parameterchanges.h>
#include <public.sdk/source/vst/hosting/plugprovider.h>
#include <public.sdk/source/vst/hosting/processdata.h>
#include <public.sdk/source/common/memorystream.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <public.sdk/source/vst/utility/stringconvert.h>

#include "wav_io.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <atomic>
#include <thread>

using namespace Steinberg;
using namespace Steinberg::Vst;

struct Handler : IComponentHandler {
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID, ParamValue) override { return kResultOk; }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(int32 flags) override { restarts |= flags; ++restartCalls; return kResultOk; }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    std::atomic<int32> restarts{0}, restartCalls{0};
};

struct OBSPlugProvider : PlugProvider {
    using PlugProvider::PlugProvider;
    bool setup(FUnknown* ctx) { return setupPlugin(ctx); }
};

struct Host {
    VST3::Hosting::Module::Ptr module;
    IPtr<OBSPlugProvider> prov;
    IComponent* comp = nullptr;
    IAudioProcessor* proc = nullptr;
    IEditController* ctrl = nullptr;
    HostApplication app;
    Handler handler;
    HostProcessData pd;
    ProcessSetup setup{};
    ProcessContext ctx{};
    ParameterChanges inChanges, outChanges;
    std::map<std::string, ParamID> params;
    int maxBlock = 480, channels = 2;
    uint32 latency = 0;
    std::string log;

    bool load(const std::string& path, int sr, SpeakerArrangement arr, int nch) {
        std::string err;
        channels = nch;
        module = VST3::Hosting::Module::create(path, err);
        if (!module) { log = "module: " + err; return false; }
        auto factory = module->getFactory();
        factory.setHostContext(&app);
        for (auto& ci : factory.classInfos())
            if (ci.category() == kVstAudioEffectClass) {
                prov = owned(new OBSPlugProvider(factory, ci, false));
                if (!prov->setup(&app)) { log = "setupPlugin failed"; return false; }
                break;
            }
        if (!prov) { log = "no audio effect class"; return false; }
        comp = prov->getComponentPtr();
        ctrl = prov->getControllerPtr();
        if (!comp || !ctrl) { log = "no component/controller"; return false; }
        ctrl->setComponentHandler(&handler);
        proc = FUnknownPtr<IAudioProcessor>(comp).getInterface();
        if (!proc) { log = "no IAudioProcessor"; return false; }
        for (int32 i = 0; i < ctrl->getParameterCount(); ++i) {
            ParameterInfo pi{};
            ctrl->getParameterInfo(i, pi);
            params[Steinberg::Vst::StringConvert::convert(pi.title)] = pi.id;
        }

        // --- OBS scanAudioBuses (1st main in + 1st aux mono/stereo, 1st main out)
        const int nIn = comp->getBusCount(kAudio, kInput), nOut = comp->getBusCount(kAudio, kOutput);
        std::vector<SpeakerArrangement> inArr, outArr;
        int mainIn = -1, mainOut = -1;
        for (int i = 0; i < nIn; ++i) {
            BusInfo bi{};
            comp->getBusInfo(kAudio, kInput, i, bi);
            if (bi.busType == kMain && mainIn < 0) { mainIn = i; inArr.push_back(arr); }
            else { SpeakerArrangement a{}; proc->getBusArrangement(kInput, i, a); inArr.push_back(a); }
        }
        for (int i = 0; i < nOut; ++i) {
            BusInfo bi{};
            comp->getBusInfo(kAudio, kOutput, i, bi);
            if (bi.busType == kMain && mainOut < 0) { mainOut = i; outArr.push_back(arr); }
            else { SpeakerArrangement a{}; proc->getBusArrangement(kOutput, i, a); outArr.push_back(a); }
        }
        if (mainIn < 0 || mainOut < 0) { log = "no main buses"; return false; }
        SpeakerArrangement nullArr = {};
        tresult res = proc->setBusArrangements(inArr.empty() ? &nullArr : inArr.data(), nIn,
                                               outArr.empty() ? &nullArr : outArr.data(), nOut);
        if (res != kResultTrue) {
            // OBS fallback: accept only if the plug-in already sits on OBS's layout
            SpeakerArrangement a{};
            if (proc->getBusArrangement(kInput, mainIn, a) != kResultTrue || a != arr) { log = "Failed to set input bus to obs speaker layout."; return false; }
            if (proc->getBusArrangement(kOutput, mainOut, a) != kResultTrue || a != arr) { log = "Failed to set output bus to obs speaker layout."; return false; }
        }
        maxBlock = sr * 10 / 1000;
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.sampleRate = sr;
        setup.maxSamplesPerBlock = maxBlock;
        ctx.state = ProcessContext::kPlaying | ProcessContext::kRecording | ProcessContext::kSystemTimeValid;
        ctx.sampleRate = sr;
        if (proc->setupProcessing(setup) != kResultOk) { log = "setupProcessing failed"; return false; }
        pd.prepare(*comp, maxBlock, kSample32);
        pd.processContext = &ctx;
        for (int i = 0; i < nIn; ++i) comp->activateBus(kAudio, kInput, i, i == mainIn);
        for (int i = 0; i < nOut; ++i) comp->activateBus(kAudio, kOutput, i, i == mainOut);
        if (comp->setActive(true) != kResultTrue) { log = "setActive failed"; return false; }
        latency = proc->getLatencySamples();
        proc->setProcessing(true);
        return true;
    }

    // OBS settings change: setProcessing(false) ... setProcessing(true) (obs-vst3.cpp 566/616)
    void restart() {
        proc->setProcessing(false);
        comp->setActive(false);
        comp->setActive(true);
        latency = proc->getLatencySamples();
        proc->setProcessing(true);
    }

    void queueParam(ParamID id, double v) {
        int32 idx = 0;
        if (auto* q = inChanges.addParameterData(id, idx)) q->addPoint(0, v, idx);
        ctrl->setParamNormalized(id, v);
    }

    bool process(const std::vector<const float*>& in, std::vector<float*>& out, int n) {
        pd.numSamples = n;
        pd.inputParameterChanges = &inChanges;
        pd.outputParameterChanges = &outChanges;
        for (int c = 0; c < channels; ++c) std::memcpy(pd.inputs[0].channelBuffers32[c], in[c], sizeof(float) * n);
        ctx.projectTimeSamples += n;
        const tresult r = proc->process(pd);
        inChanges.clearQueue();
        outChanges.clearQueue();
        for (int c = 0; c < channels; ++c) std::memcpy(out[c], pd.outputs[0].channelBuffers32[c], sizeof(float) * n);
        return r == kResultOk;
    }

    bool saveLoad() {
        // OBS stores component + controller state and restores both.
        MemoryStream cs, ks;
        if (comp->getState(&cs) != kResultOk) return false;
        ctrl->getState(&ks);
        int64 pos = 0;
        cs.seek(0, IBStream::kIBSeekSet, &pos);
        ks.seek(0, IBStream::kIBSeekSet, &pos);
        if (comp->setState(&cs) != kResultOk) return false;
        cs.seek(0, IBStream::kIBSeekSet, &pos);
        ctrl->setComponentState(&cs);
        ctrl->setState(&ks);
        return true;
    }

    void unload() {
        if (proc) proc->setProcessing(false);
        if (comp) comp->setActive(false);
        prov = nullptr;
        module = nullptr;
    }
};

static SpeakerArrangement layoutOf(const std::string& s, int& n) {
    if (s == "mono") { n = 1; return SpeakerArr::kMono; }
    if (s == "5.1") { n = 6; return SpeakerArr::k51; }
    n = 2;
    return SpeakerArr::kStereo;
}

// Feeds `x` (mono, replicated to all channels) in OBS 10 ms blocks; returns channel 0 and the last channel.
static bool runSignal(Host& h, const std::vector<float>& x, std::vector<float>& y0, std::vector<float>& yLast,
                      const std::vector<std::pair<double, std::pair<std::string, double>>>& sets, double sr, double* rt) {
    const int B = h.maxBlock, C = h.channels;
    std::vector<std::vector<float>> ib(C, std::vector<float>(B)), ob(C, std::vector<float>(B));
    std::vector<const float*> ip(C);
    std::vector<float*> op(C);
    for (int c = 0; c < C; ++c) { ip[c] = ib[c].data(); op[c] = ob[c].data(); }
    y0.assign(x.size(), 0.0f);
    yLast.assign(x.size(), 0.0f);
    size_t next = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t pos = 0; pos + B <= x.size(); pos += B) {
        while (next < sets.size() && sets[next].first * sr <= (double)pos) {
            auto it = h.params.find(sets[next].second.first);
            if (it != h.params.end()) h.queueParam(it->second, sets[next].second.second);
            else std::fprintf(stderr, "unknown parameter %s\n", sets[next].second.first.c_str());
            ++next;
        }
        for (int c = 0; c < C; ++c) std::memcpy(ib[c].data(), &x[pos], sizeof(float) * B);
        if (!h.process(ip, op, B)) return false;
        std::memcpy(&y0[pos], ob[0].data(), sizeof(float) * B);
        std::memcpy(&yLast[pos], ob[C - 1].data(), sizeof(float) * B);
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (rt) *rt = (x.size() / sr) / secs;
    return true;
}

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: see source\n"); return 2; }
    const std::string path = argv[1], cmd = argv[2];
    std::string layout = "stereo";
    int sr = 48000;
    std::vector<std::pair<double, std::pair<std::string, double>>> sets;
    std::vector<std::string> files;
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        auto kv = [&](const std::string& s, double at) {
            const auto eq = s.find('=');
            sets.push_back({at, {s.substr(0, eq), std::stod(s.substr(eq + 1))}});
        };
        if (a == "--layout") layout = argv[++i];
        else if (a == "--sr") sr = std::atoi(argv[++i]);
        else if (a == "--set") kv(argv[++i], 0.0);
        else if (a == "--set-at") { const double t = std::atof(argv[++i]); kv(argv[++i], t); }
        else files.push_back(a);
    }

    if (cmd == "run") {
        wav::Audio in;
        std::string err;
        if (files.size() != 2 || !wav::read(files[0], in, err)) { std::fprintf(stderr, "input: %s\n", err.c_str()); return 1; }
        int n = 2;
        Host h;
        const auto arrRun = layoutOf(layout, n);
        if (!h.load(path, in.sampleRate, arrRun, n)) { std::fprintf(stderr, "load: %s\n", h.log.c_str()); return 1; }
        std::vector<float> y0, yl;
        double rt = 0;
        if (!runSignal(h, in.ch[0], y0, yl, sets, in.sampleRate, &rt)) { std::fprintf(stderr, "process failed\n"); return 1; }
        wav::Audio out;
        out.sampleRate = in.sampleRate;
        out.ch = {y0};
        wav::writeFloat(files[1], out);
        std::fprintf(stderr, "StudioPulse/OBS path, %s, reported latency %u (%.0fx realtime)\n", layout.c_str(), h.latency, rt);
        h.unload();
        return 0;
    }

    if (cmd == "race") {
        // StudioPulse restartComponent(kLatencyChanged) runs on the UI thread:
        // bypass flag, setProcessing(false), setActive(false/true), setProcessing(true)
        // while the OBS audio thread keeps calling process() (the flag does not wait
        // for a call already in progress).
        int n = 2;
        const auto arr = layoutOf("stereo", n);
        Host h;
        if (!h.load(path, 48000, arr, n)) { std::fprintf(stderr, "load: %s\n", h.log.c_str()); return 1; }
        std::atomic<bool> stop{false}, bypass{false};
        std::atomic<long> blocks{0};
        std::atomic<bool> fin{true};
        std::thread audio([&] {
            const int B = h.maxBlock;
            std::vector<std::vector<float>> ib(2, std::vector<float>(B)), ob(2, std::vector<float>(B));
            std::vector<const float*> ip{ib[0].data(), ib[1].data()};
            std::vector<float*> op{ob[0].data(), ob[1].data()};
            unsigned r = 1;
            while (!stop) {
                for (int i = 0; i < B; ++i) { r = r * 1664525u + 1013904223u; ib[0][i] = ib[1][i] = ((r >> 9) / 8388608.0f - 1.0f) * 0.05f; }
                if (!bypass.load()) {
                    h.process(ip, op, B);
                    for (int i = 0; i < B; ++i) if (!std::isfinite(ob[0][i])) fin = false;
                }
                ++blocks;
            }
        });
        const int iters = files.empty() ? 300 : std::atoi(files[0].c_str());
        for (int k = 0; k < iters; ++k) {
            bypass = true;
            h.proc->setProcessing(false);
            h.comp->setActive(false);
            h.comp->setActive(true);
            h.proc->setProcessing(true);
            bypass = false;
            std::this_thread::sleep_for(std::chrono::microseconds(500 + (k % 7) * 300));
        }
        stop = true;
        audio.join();
        std::printf("race: %d re-activations while processing, %ld audio blocks, output %s\n", iters, blocks.load(),
                    fin ? "finite" : "NOT FINITE");
        if (!fin && std::getenv("GITHUB_ACTIONS")) std::printf("::error::obs_host_test: non-finite output during re-activation\n");
        h.unload();
        return fin ? 0 : 1;
    }

    // ---------------------------------------------------------------- probe
    int fails = 0;
    const bool ci = std::getenv("GITHUB_ACTIONS") != nullptr;
    auto check = [&](bool ok, const std::string& m) {
        std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", m.c_str());
        if (!ok && ci) std::printf("::error::obs_host_test: %s\n", m.c_str());
        fails += !ok;
    };
    for (std::string lay : {"mono", "stereo", "5.1"}) {
        for (int rate : {44100, 48000}) {
            int n = 2;
            Host h;
            const auto arr = layoutOf(lay, n);
            const bool ok = h.load(path, rate, arr, n);
            check(ok, "load in OBS " + lay + " @ " + std::to_string(rate) + (ok ? "" : "  -> " + h.log));
            if (!ok) continue;
            // 2 s of noise + tone; output must be finite and both outer channels carry signal
            std::vector<float> x(rate * 2);
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.2f * std::sin(6.2831853f * 200.0f * i / rate) + 0.01f * ((i * 2654435761u % 1000) / 500.0f - 1.0f);
            std::vector<float> y0, yl;
            double rt = 0;
            bool okp = runSignal(h, x, y0, yl, {}, rate, &rt);
            double e0 = 0, el = 0;
            bool fin = true;
            for (size_t i = rate; i < x.size(); ++i) { e0 += y0[i] * y0[i]; el += yl[i] * yl[i]; fin &= std::isfinite(y0[i]) && std::isfinite(yl[i]); }
            char b[200];
            std::snprintf(b, sizeof b, "process %s @ %d: finite, first/last channel identical (energy %.3f / %.3f), %.0fx realtime", lay.c_str(), rate, e0, el, rt);
            check(okp && fin && e0 > 1e-4 && std::abs(e0 - el) <= 1e-6 * e0, b);
            h.unload();
        }
    }

    // latency, parameters, state, bypass, restart, latency switch (stereo, 48 kHz)
    {
        int n = 2;
        Host h;
        const auto arrS = layoutOf("stereo", n);
        h.load(path, 48000, arrS, n);
        std::printf("  info  parameters:");
        for (auto& [k, v] : h.params) std::printf(" [%s]", k.c_str());
        std::printf("\n");
        check(h.latency == 0, "Zero mode reports 0 samples at load (got " + std::to_string(h.latency) + ")");

        // impulse through the OBS path: actual delay
        auto delayOf = [&](Host& hh) {
            std::vector<float> x(48000, 0.0f), y0, yl;
            x[10000] = 0.5f;
            runSignal(hh, x, y0, yl, {}, 48000, nullptr);
            int arg = 0;
            float mx = 0;
            for (int i = 0; i < 48000; ++i) if (std::abs(y0[i]) > mx) { mx = std::abs(y0[i]); arg = i; }
            return arg - 10000;
        };
        const int d0 = delayOf(h);
        check(d0 == 0, "Zero mode: impulse comes out after " + std::to_string(d0) + " samples");

        // Low mode via parameter (as the OBS editor would send it)
        h.handler.restarts = h.handler.restartCalls = 0;
        h.queueParam(h.params["Latency Mode"], 1.0);
        std::vector<float> s(4800, 0.0f), a, b2;
        runSignal(h, s, a, b2, {}, 48000, nullptr);
        // JUCE delivers restartComponent asynchronously (from its message thread): wait for it.
        for (int w = 0; w < 200 && !(h.handler.restarts.load() & kLatencyChanged); ++w)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const uint32 latLow = h.proc->getLatencySamples();
        check(latLow == 240, "Low mode reports 240 samples (got " + std::to_string(latLow) + ")");
        check(h.handler.restarts.load() & kLatencyChanged, "Low mode asks the host to restart for the new latency (restartComponent kLatencyChanged)");
        const int d1 = delayOf(h);
        check(d1 == 240, "Low mode: impulse comes out after " + std::to_string(d1) + " samples (OBS ignores reported latency)");
        h.queueParam(h.params["Latency Mode"], 0.0);
        runSignal(h, s, a, b2, {}, 48000, nullptr);

        // state round trip through component + controller streams
        h.queueParam(h.params["Noise Reduction"], 0.25);
        runSignal(h, s, a, b2, {}, 48000, nullptr);
        const bool sl = h.saveLoad();
        const double nr = h.ctrl->getParamNormalized(h.params["Noise Reduction"]);
        char m[120];
        std::snprintf(m, sizeof m, "state save/load (component + controller): Noise Reduction %.3f", nr);
        check(sl && std::abs(nr - 0.25) < 1e-3, m);
        h.queueParam(h.params["Noise Reduction"], 0.5);

        // bypass: output == input (Zero mode)
        h.queueParam(h.params["Bypass"], 1.0);
        std::vector<float> x(48000), y0, yl;
        for (int i = 0; i < 48000; ++i) x[i] = 0.3f * std::sin(0.01f * i) + 0.02f * std::sin(1.3f * i);
        runSignal(h, x, y0, yl, {}, 48000, nullptr);
        double md = 0;
        for (int i = 4800; i < 48000; ++i) md = std::max(md, (double)std::abs(y0[i] - x[i]));
        std::snprintf(m, sizeof m, "Bypass: output equals input (max diff %.2e)", md);
        check(md < 1e-6, m);
        h.queueParam(h.params["Bypass"], 0.0);

        // OBS restarts the plug-in when settings change: keep processing afterwards
        h.restart();
        runSignal(h, x, y0, yl, {}, 48000, nullptr);
        bool fin = true;
        for (float v : y0) fin &= std::isfinite(v);
        check(fin, "OBS-style restart (setProcessing/setActive) keeps working");
        h.unload();
    }
    std::printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "ALL PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
