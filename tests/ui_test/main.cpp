// UI test: runs audio through PulseNS1Processor, opens the editor, renders it
// to PNG and drives the type-in readouts.
//
//   vk_ui_test <input.wav|-> <out_dir> [seconds_of_audio]
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const juce::String& msg) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", msg.toRawUTF8());
    if (!ok) ++failures;
}

static float paramValue(PulseNS1Processor& p, const char* id) {
    return p.state().getRawParameterValue(id)->load();
}

static void typeInto(ui::Readout& r, const juce::String& s, bool enter = true) {
    r.beginEdit();
    r.editor()->setText(s, false);
    if (enter) r.commit(); else r.cancel();
}

static void pump(int ms) {
    juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: vk_ui_test <input.wav|-> <out_dir> [seconds]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    outDir.createDirectory();
    const double seconds = argc > 3 ? juce::String(argv[3]).getDoubleValue() : 6.0;

    PulseNS1Processor proc;
    proc.prepareToPlay(48000.0, 512);

    // ---- feed audio so the meters show something real
    juce::AudioBuffer<float> audio;
    if (juce::String(argv[1]) != "-") {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd(fm.createReaderFor(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1])));
        if (rd) {
            const int n = (int)juce::jmin<juce::int64>(rd->lengthInSamples, (juce::int64)(seconds * rd->sampleRate));
            audio.setSize(2, n);
            rd->read(&audio, 0, n, 0, true, true);
        }
    }
    {
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> blk(2, 512);
        for (int pos = 0; pos + 512 <= audio.getNumSamples(); pos += 512) {
            for (int c = 0; c < 2; ++c) blk.copyFrom(c, 0, audio, c, pos, 512);
            proc.processBlock(blk, midi);
        }
    }

    std::printf("[editor]\n");
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* ed = dynamic_cast<PulseNS1Editor*>(base.get());
    check(ed != nullptr, "editor is PulseNS1Editor");
    if (!ed) return 1;
    check(ed->getWidth() == PulseNS1Editor::kW && ed->getHeight() == PulseNS1Editor::kH, "native size 760 x 849");
    ed->setVisible(true);
    pump(1300); // let meters settle / peak hold fill

    auto snap = [&](const juce::String& name, float scale) {
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
        juce::FileOutputStream os(outDir.getChildFile(name));
        os.setPosition(0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream(img, os);
        return img;
    };
    snap("editor_1x.png", 1.0f);
    snap("editor_2x.png", 2.0f);

    std::printf("[type-in readouts]\n");
    auto* rRed = ed->readoutFor(ParamID::reduction);
    auto* rThr = ed->readoutFor(ParamID::clickThreshold);
    auto* rBr = ed->readoutFor(ParamID::breathLevel);
    auto* rMix = ed->readoutFor(ParamID::mix);
    auto* rClk = ed->readoutFor(ParamID::clickReduction);

    typeInto(*rRed, "18.5");
    check(std::abs(paramValue(proc, ParamID::reduction) - 18.5f) < 0.06f, "Noise Reduction: '18.5' -> 18.5 dB");
    typeInto(*rRed, "+42 dB");
    check(std::abs(paramValue(proc, ParamID::reduction) - 42.0f) < 0.06f, "Noise Reduction: '+42 dB' -> 42 dB");
    typeInto(*rRed, "99");
    check(std::abs(paramValue(proc, ParamID::reduction) - 60.0f) < 0.06f, "Noise Reduction: '99' clamps to 60 dB");
    typeInto(*rThr, "-36dBFS");
    check(std::abs(paramValue(proc, ParamID::clickThreshold) + 36.0f) < 0.06f, "Click Threshold: '-36dBFS' -> -36");
    typeInto(*rThr, "5");
    check(std::abs(paramValue(proc, ParamID::clickThreshold) - 0.0f) < 0.06f, "Click Threshold: '5' clamps to 0");
    typeInto(*rBr, "-15");
    check(std::abs(paramValue(proc, ParamID::breathLevel) - 15.0f) < 0.06f, "Breath Level: '-15' -> 15 dB below speech");
    typeInto(*rBr, "9");
    check(std::abs(paramValue(proc, ParamID::breathLevel) - 9.0f) < 0.06f, "Breath Level: '9' -> 9 dB below speech");
    typeInto(*rMix, "75%");
    check(std::abs(paramValue(proc, ParamID::mix) - 75.0f) < 0.06f, "Mix: '75%' -> 75 %");
    typeInto(*rMix, "abc");
    check(std::abs(paramValue(proc, ParamID::mix) - 75.0f) < 0.06f, "Mix: 'abc' is rejected (value unchanged)");
    typeInto(*rClk, "20", false);
    check(std::abs(paramValue(proc, ParamID::clickReduction) - 8.0f) < 0.06f, "Esc cancels (Click Reduction stays 8)");
    typeInto(*rClk, "12,5");
    check(std::abs(paramValue(proc, ParamID::clickReduction) - 12.5f) < 0.06f, "Click Reduction: '12,5' -> 12.5 dB");
    pump(200);
    check(rRed->valueText() == "+60.0" && rBr->valueText() == "-9.0" && rMix->valueText() == "75",
          "readouts show new values (" + rRed->valueText() + ", " + rBr->valueText() + ", " + rMix->valueText() + ")");

    std::printf("[bypass]\n");
    auto* bp = proc.getBypassParameter();
    check(bp != nullptr && bp->getName(32) == "Bypass", "host bypass parameter is exposed");

    std::printf("[scaling]\n");
    ed->setSize(PulseNS1Editor::kW * 5 / 4, PulseNS1Editor::kH * 5 / 4);
    pump(100);
    check(ed->getWidth() == 950, "editor scales to 125 %");
    snap("editor_125.png", 1.0f);

    base.reset();
    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
