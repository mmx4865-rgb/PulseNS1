// UI test: runs audio through PulseNS1Processor, opens the editor, and for each
// of the four themes renders it to PNG, types into every value display and
// drags the faders / ring dials.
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

static float paramValue(PulseNS1Processor& p, const char* id) { return p.state().getRawParameterValue(id)->load(); }

static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

static void typeInto(ui::Readout& r, const juce::String& s, bool enter = true) {
    r.beginEdit();
    r.editor()->setText(s, false);
    if (enter) r.commit(); else r.cancel();
    pump(5);
}

// Synthetic mouse press + drag on a component (local coordinates).
static void drag(juce::Component& c, juce::Point<float> from, juce::Point<float> to) {
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto t0 = juce::Time::getCurrentTime();
    auto ev = [&](juce::Point<float> p, bool dragged, juce::ModifierKeys mods) {
        return juce::MouseEvent(src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t0, from, t0, 1, dragged);
    };
    const auto down = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier);
    c.mouseDown(ev(from, false, down));
    for (int i = 1; i <= 8; ++i) c.mouseDrag(ev(from + (to - from) * ((float)i / 8.0f), true, down));
    c.mouseUp(ev(to, true, juce::ModifierKeys()));
}

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: vk_ui_test <input.wav|-> <out_dir> [seconds]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    outDir.createDirectory();
    const double seconds = argc > 3 ? juce::String(argv[3]).getDoubleValue() : 6.0;

    PulseNS1Processor proc;
    proc.setRateAndBufferSizeDetails(48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    juce::AudioBuffer<float> audio;
    if (juce::String(argv[1]) != "-") {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd(
            fm.createReaderFor(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1])));
        if (rd) {
            const int n = (int)juce::jmin<juce::int64>(rd->lengthInSamples, (juce::int64)(seconds * rd->sampleRate));
            audio.setSize(2, n);
            rd->read(&audio, 0, n, 0, true, true);
        }
    }
    auto feed = [&] {
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> blk(2, 512);
        for (int pos = 0; pos + 512 <= audio.getNumSamples(); pos += 512) {
            for (int c = 0; c < 2; ++c) blk.copyFrom(c, 0, audio, c, pos, 512);
            proc.processBlock(blk, midi);
        }
    };
    feed();

    std::printf("[editor]\n");
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* ed = dynamic_cast<PulseNS1Editor*>(base.get());
    check(ed != nullptr, "editor is PulseNS1Editor");
    if (!ed) return 1;
    check(ed->theme() == 0 && ed->getWidth() == 760 && ed->getHeight() == 849, "default theme A at 760 x 849");
    ed->setVisible(true);

    auto snap = [&](const juce::String& name, float scale) {
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
        juce::FileOutputStream os(outDir.getChildFile(name));
        os.setPosition(0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream(img, os);
    };

    const char* tName[4] = {"A", "B", "C", "D"};
    for (int t = 0; t < ui::kNumThemes; ++t) {
        std::printf("[theme %s]\n", tName[t]);
        ed->setTheme(t);
        // reset to the mock-up values for the snapshot
        typeInto(*ed->readoutFor(ParamID::reduction), "18.1");
        typeInto(*ed->readoutFor(ParamID::clickReduction), "7.4");
        typeInto(*ed->readoutFor(ParamID::clickThreshold), "-30");
        typeInto(*ed->readoutFor(ParamID::breathLevel), "12");
        typeInto(*ed->readoutFor(ParamID::mix), "100");
        feed();
        pump(1300);
        const auto n = ed->nativeSize();
        check(ed->getWidth() == n.x && ed->getHeight() == n.y,
              "size " + juce::String(ed->getWidth()) + " x " + juce::String(ed->getHeight()));
        check((int)proc.state().state.getProperty("uiTheme", -1) == t, "theme stored in plug-in state");
        snap(juce::String("theme_") + tName[t] + ".png", 1.0f);
        snap(juce::String("theme_") + tName[t] + "@2x.png", 2.0f);

        // every control visible and inside the window
        auto& c = ed->controls();
        bool inside = true;
        const auto win = juce::Rectangle<int>(0, 0, n.x, n.y);
        for (int i = 0; i < ui::kNumCtl; ++i)
            inside &= c.knob[i]->isVisible() && win.contains(c.knob[i]->getBounds()) && win.contains(c.read[i]->getBounds());
        inside &= win.contains(c.breath->getBounds()) && win.contains(c.bypass->getBounds()) &&
                  win.contains(c.latency->getBounds()) && win.contains(c.picker->getBounds());
        check(inside, "all controls inside the window");

        // typing (every theme)
        auto* rRed = ed->readoutFor(ParamID::reduction);
        auto* rThr = ed->readoutFor(ParamID::clickThreshold);
        auto* rBr = ed->readoutFor(ParamID::breathLevel);
        auto* rMix = ed->readoutFor(ParamID::mix);
        auto* rClk = ed->readoutFor(ParamID::clickReduction);
        typeInto(*rRed, "+42 dB");
        check(std::abs(paramValue(proc, ParamID::reduction) - 42.0f) < 0.06f, "type '+42 dB' -> Noise Reduction 42");
        typeInto(*rRed, "99");
        check(std::abs(paramValue(proc, ParamID::reduction) - 60.0f) < 0.06f, "type '99' clamps to 60");
        typeInto(*rThr, "-36dBFS");
        check(std::abs(paramValue(proc, ParamID::clickThreshold) + 36.0f) < 0.06f, "type '-36dBFS' -> Click Threshold -36");
        typeInto(*rBr, "-15");
        check(std::abs(paramValue(proc, ParamID::breathLevel) - 15.0f) < 0.06f, "type '-15' -> Breath Level 15 below speech");
        typeInto(*rMix, "75%");
        check(std::abs(paramValue(proc, ParamID::mix) - 75.0f) < 0.06f, "type '75%' -> Mix 75");
        typeInto(*rMix, "abc");
        check(std::abs(paramValue(proc, ParamID::mix) - 75.0f) < 0.06f, "type 'abc' is rejected");
        typeInto(*rClk, "8");
        typeInto(*rClk, "20", false);
        check(std::abs(paramValue(proc, ParamID::clickReduction) - 8.0f) < 0.06f, "Esc cancels");
        typeInto(*rClk, "12,5");
        check(std::abs(paramValue(proc, ParamID::clickReduction) - 12.5f) < 0.06f, "type '12,5' -> 12.5");
        check(rRed->valueText(true) == "+60.0" && rBr->valueText() == "-15.0" && rMix->valueText() == "75",
              "displays follow (" + rRed->valueText(true) + ", " + rBr->valueText() + ", " + rMix->valueText() + ")");

        // dragging: faders (B, C, D) and rotary/ring controls (A, D)
        for (int i = 0; i < ui::kNumCtl; ++i) {
            auto* k = c.knob[i];
            const auto b = k->getLocalBounds().toFloat();
            const double before = k->getValue();
            if (k->isHorizontal()) {
                const float x25 = (float)k->getPositionOfValue(k->proportionOfLengthToValue(0.25));
                const float x80 = (float)k->getPositionOfValue(k->proportionOfLengthToValue(0.80));
                drag(*k, {x25, b.getCentreY()}, {x80, b.getCentreY()});
                const double p = k->valueToProportionOfLength(k->getValue());
                check(std::abs(p - 0.80) < 0.02, "fader " + juce::String(i) + " follows the mouse (" + juce::String(p, 3) + ")");
            } else {
                typeInto(*c.read[i], juce::String(k->proportionOfLengthToValue(0.5)));
                drag(*k, b.getCentre(), b.getCentre().translated(0, -60));
                check(k->getValue() > k->proportionOfLengthToValue(0.5) + 1e-3, "knob " + juce::String(i) + " turns up when dragged up");
            }
            juce::ignoreUnused(before);
        }
        // latency selector and keys
        const bool br0 = c.breath->getToggleState();
        c.breath->triggerClick();
        pump(20);
        check(c.breath->getToggleState() != br0 && (paramValue(proc, ParamID::breathControl) > 0.5f) != br0, "breath key toggles");
        c.breath->triggerClick();
        pump(20);
        {
            auto& s = *c.latency;
            const auto b = s.getLocalBounds().toFloat();
            drag(s, {b.getRight() - 4, b.getCentreY()}, {b.getRight() - 4, b.getCentreY()});
            check(juce::roundToInt(paramValue(proc, ParamID::latencyMode)) == 1, "latency -> Low (5 ms)");
            drag(s, {b.getX() + 4, b.getCentreY()}, {b.getX() + 4, b.getCentreY()});
            check(juce::roundToInt(paramValue(proc, ParamID::latencyMode)) == 0, "latency -> Zero (0 ms)");
        }
    }

    std::printf("[theme picker / persistence]\n");
    {
        auto& p = *ed->controls().picker;
        const auto b = p.getLocalBounds().toFloat();
        drag(p, {b.getWidth() * 0.375f, b.getCentreY()}, {b.getWidth() * 0.375f, b.getCentreY()}); // segment "B"
        pump(100);
        check(ed->theme() == 1, "clicking 'B' on the picker switches to theme B");
        ed->setTheme(3);
        base.reset();
        base.reset(proc.createEditor());
        ed = dynamic_cast<PulseNS1Editor*>(base.get());
        check(ed && ed->theme() == 3, "theme is restored when the editor reopens");
        juce::MemoryBlock mb;
        proc.getStateInformation(mb);
        PulseNS1Processor proc2;
        proc2.setStateInformation(mb.getData(), (int)mb.getSize());
        std::unique_ptr<juce::AudioProcessorEditor> e2(proc2.createEditor());
        check(dynamic_cast<PulseNS1Editor*>(e2.get())->theme() == 3, "theme is saved with the session (state blob)");
    }

    std::printf("[bypass]\n");
    auto* bp = proc.getBypassParameter();
    check(bp != nullptr && bp->getName(32) == "Bypass", "host bypass parameter is exposed");

    std::printf("[scaling]\n");
    ed->setTheme(0);
    ed->setSize(760 * 5 / 4, 849 * 5 / 4);
    pump(100);
    check(ed->getWidth() == 950 && std::abs(ed->zoom() - 1.25f) < 0.01f, "editor scales to 125 %");
    snap("theme_A_125.png", 1.0f);
    ed->setTheme(2);
    check(ed->getWidth() == juce::roundToInt(700 * 1.25f), "zoom is kept when switching theme");
    ed->setSize(760, 849);

    base.reset();
    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
