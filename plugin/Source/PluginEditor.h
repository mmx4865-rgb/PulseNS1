#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "ConsoleUI.h"
#include "PluginProcessor.h"

// PulseNS1 "vintage console" editor. Native size 760 x 849, scalable 70..150 %.
class PulseNS1Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PulseNS1Editor(PulseNS1Processor&);
    ~PulseNS1Editor() override;

    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff05070a)); }

    static constexpr int kW = 760, kH = 849;

    // Used by the host test to exercise typing into a readout.
    ui::Readout* readoutFor(const juce::String& paramId);

private:
    void timerCallback() override;

    // Static artwork (sections, labels, wood, screws), cached as an image.
    struct Background : juce::Component {
        explicit Background(PulseNS1Editor& e) : ed(e) { setBufferedToImage(true); setInterceptsMouseClicks(false, false); }
        void paint(juce::Graphics&) override;
        PulseNS1Editor& ed;
    };
    // Band-gain LEDs and meter strips, repainted ~30x per second.
    struct Live : juce::Component {
        explicit Live(PulseNS1Editor& e) : ed(e) { setInterceptsMouseClicks(false, false); setOpaque(false); }
        void paint(juce::Graphics&) override;
        PulseNS1Editor& ed;
    };

    PulseNS1Processor& proc_;
    ui::ConsoleLookAndFeel lnf_;
    juce::TooltipWindow tooltips_{this, 600};
    juce::Component panel_;
    Background bg_{*this};
    Live live_{*this};

    ui::Knob kReduction_, kClickRed_, kClickThr_, kBreathLvl_, kMix_;
    ui::Readout rReduction_, rClickRed_, rClickThr_, rBreathLvl_, rMix_;
    ui::LampKey breathKey_;
    ui::SlideSwitch latency_;
    ui::BigKey bypass_;

    // meter state
    float bands_[vk::kNumBands] = {};
    float in_ = -120, out_ = -120, inHold_ = -120, outHold_ = -120;
    int inHoldT_ = 0, outHoldT_ = 0;
    float nr_ = 0, click_ = 0, breath_ = 0, open_ = 0, vad_ = 0;
    double shownRate_ = 0;
    int shownLatency_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PulseNS1Editor)
};
