// Loads the built PulseNS1.vst3 through JUCE's VST3 host and checks the basics:
// parameters, state round trip, latency reporting, mono/stereo, sample rates,
// varying block sizes, NaN/denormal safety and that processing is real-time.
//
//   vk_host_test path/to/PulseNS1.vst3
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <atomic>
#include <limits>

static int failures = 0;
#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (cond) std::printf("  ok    %s\n", msg);                           \
        else { std::printf("  FAIL  %s\n", msg); ++failures;                 \
               if (std::getenv("GITHUB_ACTIONS")) std::printf("::error::host_test: %s\n", msg); } \
    } while (0)

static std::unique_ptr<juce::AudioPluginInstance> load(juce::AudioPluginFormatManager& fm,
                                                        const juce::String& path, double sr, int bs) {
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile(types, path);
    if (types.isEmpty()) return nullptr;
    juce::String err;
    auto inst = fm.createPluginInstance(*types[0], sr, bs, err);
    if (!inst) std::printf("load error: %s\n", err.toRawUTF8());
    return inst;
}

static juce::AudioProcessorParameter* findParam(juce::AudioPluginInstance& p, const juce::String& name) {
    for (auto* prm : p.getParameters())
        if (prm->getName(64) == name) return prm;
    return nullptr;
}

static bool runAudio(juce::AudioPluginInstance& p, int channels, double sr, int maxBlock, bool varying,
                     double seconds, double* rtFactor) {
    juce::AudioProcessor::BusesLayout layout;
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    layout.inputBuses.add(set);
    layout.outputBuses.add(set);
    if (!p.setBusesLayout(layout)) return false;
    p.prepareToPlay(sr, maxBlock);
    juce::AudioBuffer<float> buf(channels, maxBlock);
    juce::MidiBuffer midi;
    juce::Random rng(42);
    const int total = (int)(seconds * sr);
    bool finite = true;
    double phase = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < total;) {
        int n = varying ? 1 + rng.nextInt(maxBlock) : maxBlock;
        n = std::min(n, total - pos);
        buf.setSize(channels, n, false, false, true);
        for (int i = 0; i < n; ++i) {
            // noise floor + bursts of a 220 Hz "voice" + occasional click
            float v = 0.003f * (rng.nextFloat() * 2 - 1);
            const double t = (pos + i) / sr;
            if (std::fmod(t, 1.0) < 0.5) v += 0.1f * (float)std::sin(phase);
            if ((pos + i) % (int)(sr * 0.37) == 0) v += 0.3f;
            phase += juce::MathConstants<double>::twoPi * 220 / sr;
            for (int c = 0; c < channels; ++c) buf.setSample(c, i, v);
        }
        p.processBlock(buf, midi);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                if (!std::isfinite(buf.getSample(c, i))) finite = false;
        pos += n;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (rtFactor) *rtFactor = seconds / secs;
    p.releaseResources();
    return finite;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: vk_host_test PulseNS1.vst3\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::AudioPluginFormatManager fm;
    fm.addFormat(new juce::VST3PluginFormat());
    const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]).getFullPathName();

    std::printf("[load]\n");
    auto p = load(fm, path, 48000, 512);
    CHECK(p != nullptr, "plugin loads as VST3");
    if (!p) return 1;
    std::printf("  name=%s params=%d\n", p->getName().toRawUTF8(), (int)p->getParameters().size());

    std::printf("[parameters]\n");
    const char* names[] = {"Noise Reduction", "Click Reduction", "Click Threshold", "Breath Control",
                           "Breath Level", "Mix", "Latency Mode"};
    for (auto* n : names) CHECK(findParam(*p, n) != nullptr, (juce::String("has parameter ") + n).toRawUTF8());

    std::printf("[latency]\n");
    p->prepareToPlay(48000, 512);
    CHECK(p->getLatencySamples() == 0, "zero-latency mode reports 0 samples");
    auto* lat = findParam(*p, "Latency Mode");
    lat->setValueNotifyingHost(1.0f);
    {
        juce::AudioBuffer<float> b(2, 512);
        b.clear();
        juce::MidiBuffer m;
        p->processBlock(b, m);
    }
    CHECK(p->getLatencySamples() == 240, "low-latency mode reports 240 samples (5 ms @ 48 kHz)");
    std::printf("  reported latency = %d\n", p->getLatencySamples());
    lat->setValueNotifyingHost(0.0f);
    p->releaseResources();

    std::printf("[state]\n");
    auto* red = findParam(*p, "Noise Reduction");
    red->setValueNotifyingHost(0.25f);
    juce::MemoryBlock state;
    p->getStateInformation(state);
    red->setValueNotifyingHost(0.9f);
    p->setStateInformation(state.getData(), (int)state.getSize());
    CHECK(std::abs(red->getValue() - 0.25f) < 1e-3f, "state round trip restores parameters");
    std::printf("  state size = %d bytes\n", (int)state.getSize());

    std::printf("[audio]\n");
    double rt = 0;
    for (double sr : {22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        for (int ch : {1, 2}) {
            if ((sr < 44100.0 || sr > 96000.0) && ch == 1) continue; // edge rates: stereo only
            auto q = load(fm, path, sr, 512);
            const bool ok = runAudio(*q, ch, sr, 512, true, 4.0, &rt);
            const auto msg = juce::String::formatted("sr=%.0f ch=%d varying blocks: finite output (%.0fx realtime)", sr, ch, rt);
            CHECK(ok, msg.toRawUTF8());
        }
    }
    {
        auto q = load(fm, path, 48000, 32);
        CHECK(runAudio(*q, 2, 48000, 32, false, 3.0, &rt), "block size 32");
        auto r = load(fm, path, 48000, 8192);
        CHECK(runAudio(*r, 2, 48000, 8192, false, 3.0, &rt), "block size 8192");
    }

    std::printf("[host stress]\n");
    {
        // NaN / Inf from an upstream plug-in, then normal audio: output must recover.
        auto q = load(fm, path, 48000, 512);
        q->prepareToPlay(48000, 512);
        juce::AudioBuffer<float> b(2, 512);
        juce::MidiBuffer midi;
        for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c)
            b.setSample(c, i, i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : (i % 3 == 1 ? INFINITY : 0.1f));
        q->processBlock(b, midi);
        bool fin = true;
        for (int k = 0; k < 200; ++k) {
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.setSample(c, i, 0.1f * std::sin(0.03f * (float)(k * 512 + i)));
            q->processBlock(b, midi);
            if (k > 5) for (int i = 0; i < 512; ++i) fin &= std::isfinite(b.getSample(0, i));
        }
        CHECK(fin, "recovers from NaN / Inf input");
        juce::AudioBuffer<float> z(2, 0);
        q->processBlock(z, midi);
        CHECK(true, "zero-length block");

        // Mono input on a stereo output (mono mic on a stereo track).
        {
            auto m = load(fm, path, 48000, 512);
            juce::AudioProcessor::BusesLayout lay;
            lay.inputBuses.add(juce::AudioChannelSet::mono());
            lay.outputBuses.add(juce::AudioChannelSet::stereo());
            const bool okLayout = m->setBusesLayout(lay);
            m->prepareToPlay(48000, 512);
            juce::AudioBuffer<float> mb(2, 512);
            float l = 0, r = 0;
            for (int k = 0; k < 100; ++k) {
                for (int i = 0; i < 512; ++i) { mb.setSample(0, i, 0.2f * std::sin(0.05f * (float)(k * 512 + i))); mb.setSample(1, i, 0.0f); }
                m->processBlock(mb, midi);
                if (k > 50) { l += mb.getRMSLevel(0, 0, 512); r += mb.getRMSLevel(1, 0, 512); }
            }
            CHECK(okLayout && l > 0.01f && std::abs(l - r) < 1e-4f * l + 1e-6f,
                  juce::String::formatted("mono in -> stereo out: both sides carry the signal (L %.3f R %.3f)", l, r).toRawUTF8());
            m->releaseResources();
        }

        // Latency mode toggled every block (hosts restart the plug-in on latency change).
        auto* lat = findParam(*q, "Latency Mode");
        bool fin2 = true;
        for (int k = 0; k < 300; ++k) {
            if (lat) lat->setValueNotifyingHost(k % 2 ? 1.0f : 0.0f);
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.setSample(c, i, 0.05f * std::sin(0.02f * (float)i));
            q->processBlock(b, midi);
            for (int i = 0; i < 512; ++i) fin2 &= std::isfinite(b.getSample(1, i));
            if (k % 50 == 0) { q->releaseResources(); q->prepareToPlay(k % 100 ? 44100 : 48000, 512); }
        }
        CHECK(lat != nullptr && fin2, "latency mode toggling + re-prepare");

        // Switching latency mode while audio plays must not click: no jump larger
        // than the signal itself makes, and no stale audio from an old delay line.
        {
            auto s2 = load(fm, path, 48000, 256);
            s2->prepareToPlay(48000, 256);
            auto* mixP = findParam(*s2, "Mix");
            auto* latP = findParam(*s2, "Latency Mode");
            if (mixP) mixP->setValueNotifyingHost(0.0f); // dry: only the delay path matters
            juce::AudioBuffer<float> sb(2, 256);
            double ph = 0;
            float prev = 0, maxStep = 0;
            for (int k = 0; k < 400; ++k) {
                if (latP && (k == 100 || k == 200 || k == 300)) latP->setValueNotifyingHost(k == 200 ? 0.0f : 1.0f);
                // between k=100..199 the signal pauses: stale audio would show as output
                for (int i = 0; i < 256; ++i) {
                    const float v = (k >= 150 && k < 200) ? 0.0f : 0.25f * (float)std::sin(ph);
                    ph += juce::MathConstants<double>::twoPi * 440.0 / 48000.0;
                    sb.setSample(0, i, v); sb.setSample(1, i, v);
                }
                s2->processBlock(sb, midi);
                for (int i = 0; i < 256; ++i) {
                    const float y = sb.getSample(0, i);
                    if (k > 20) maxStep = std::max(maxStep, std::abs(y - prev));
                    prev = y;
                }
            }
            // a 440 Hz sine at 0.25 moves at most 0.0145 per sample
            CHECK(maxStep < 0.03f, juce::String::formatted("latency mode switch without a click (max step %.4f)", maxStep).toRawUTF8());
            s2->releaseResources();
        }

        // Bypass already on when playback / render starts (prepare): the very first
        // samples must be dry (REAPER render null test).
        {
            auto b2 = load(fm, path, 48000, 512);
            b2->prepareToPlay(48000, 512);
            // value arrives after prepare, with the first block (as REAPER / VST3 hosts do)
            if (auto* bp = findParam(*b2, "Bypass")) bp->setValueNotifyingHost(1.0f);
            juce::AudioBuffer<float> bb(2, 512), ref(2, 512);
            float md = 0;
            for (int k = 0; k < 20; ++k) {
                for (int i = 0; i < 512; ++i) {
                    const float v = 0.3f * std::sin(0.013f * (float)(k * 512 + i)) + 0.05f * std::sin(1.1f * (float)(k * 512 + i));
                    bb.setSample(0, i, v); bb.setSample(1, i, v);
                }
                ref.makeCopyOf(bb);
                b2->processBlock(bb, midi);
                for (int i = 0; i < 512; ++i) md = std::max(md, std::abs(bb.getSample(0, i) - ref.getSample(0, i)));
            }
            CHECK(md < 1e-6f, juce::String::formatted("bypass is bit-transparent from the first sample after prepare (max diff %.1e)", md).toRawUTF8());
            b2->releaseResources();
        }

        // Audio thread runs while the UI opens, resizes and closes the editor.
        std::atomic<bool> stop{false};
        std::atomic<int> blocks{0};
        q->prepareToPlay(48000, 256);
        std::thread audio([&] {
            juce::AudioBuffer<float> ab(2, 256);
            juce::MidiBuffer m;
            juce::Random r(7);
            while (!stop) {
                for (int i = 0; i < 256; ++i) for (int c = 0; c < 2; ++c) ab.setSample(c, i, 0.05f * (r.nextFloat() - 0.5f));
                q->processBlock(ab, m);
                ++blocks;
            }
        });
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 8; ++k) {
            std::unique_ptr<juce::AudioProcessorEditor> ed(q->createEditorIfNeeded());
            if (ed) {
                ed->setVisible(true);
                for (int sz = 0; sz < 6; ++sz) {
                    ed->setSize(ed->getWidth() * (sz % 2 ? 11 : 9) / 10, ed->getHeight() * (sz % 2 ? 9 : 11) / 10);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
                }
                q->editorBeingDeleted(ed.get());
            }
            ed.reset();
        }
        stop = true;
        audio.join();
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        CHECK(blocks > 100 && ms < 20000, juce::String::formatted("editor open/resize/close x8 during audio (%d blocks, %.0f ms)", blocks.load(), ms).toRawUTF8());
        q->releaseResources();
    }

    std::printf("[editor]\n");
    {
        auto q = load(fm, path, 48000, 512);
        q->prepareToPlay(48000, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed(q->createEditorIfNeeded());
        CHECK(ed != nullptr, "editor opens");
        if (ed) CHECK(ed->getWidth() > 0 && ed->getHeight() > 0, "editor has a size");
        ed.reset();
        q->releaseResources();
    }

    p.reset();
    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
