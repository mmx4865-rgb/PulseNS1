#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "ConsoleUI.h"
#include "PluginProcessor.h"

// PulseNS1 editor with four switchable themes (A vintage console, B dark glass,
// C cream studio, D neon holo). Every value display accepts typed input.
// The chosen theme is stored in the plug-in state ("uiTheme"). Scalable 70..150 %.
class PulseNS1Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PulseNS1Editor(PulseNS1Processor&);
    ~PulseNS1Editor() override;

    void resized() override;
    void paint(juce::Graphics& g) override;

    // Switch theme (0..3). Keeps the current zoom factor.
    void setTheme(int index);
    int theme() const { return themeIndex_; }
    juce::Point<int> nativeSize() const { return skin_.theme->size(); }
    float zoom() const { return zoom_; }

    // Used by the tests to drive the UI.
    ui::Readout* readoutFor(const juce::String& paramId);
    ui::Knob* knobFor(const juce::String& paramId);
    ui::Controls& controls() { return ctl_; }
    // Region repainted on every meter tick, in editor coordinates.
    juce::Rectangle<int> liveAreaInEditor() const {
        return getLocalArea(&panel_, skin_.theme->liveArea());
    }

private:
    void timerCallback() override;
    void applySizeLimits();

    struct Background : juce::Component {
        explicit Background(PulseNS1Editor& e) : ed(e) { setBufferedToImage(true); setInterceptsMouseClicks(false, false); }
        void paint(juce::Graphics& g) override { ed.skin_.theme->paintBackground(g, ed.live_); }
        PulseNS1Editor& ed;
    };
    struct LiveLayer : juce::Component {
        explicit LiveLayer(PulseNS1Editor& e) : ed(e) { setInterceptsMouseClicks(false, false); }
        void paint(juce::Graphics& g) override { ed.skin_.theme->paintLive(g, ed.live_); }
        PulseNS1Editor& ed;
    };

    PulseNS1Processor& proc_;
    // Fonts and shared art live as long as an editor is open (declared first, so
    // they outlive every component below).
    juce::SharedResourcePointer<ui::Fonts> fonts_;
    ui::Skin skin_;
    std::unique_ptr<ui::Theme> themeObj_;
    int themeIndex_ = 0;
    float zoom_ = 1.0f;
    bool settingTheme_ = false;

    ui::SkinLookAndFeel lnf_{skin_};
    juce::TooltipWindow tooltips_{this, 600};
    juce::Component panel_;
    Background bg_{*this};
    LiveLayer liveLayer_{*this};

    std::unique_ptr<ui::Knob> knobs_[ui::kNumCtl];
    std::unique_ptr<ui::Readout> reads_[ui::kNumCtl];
    ui::Key breath_, bypass_;
    ui::Selector latency_;
    ui::ThemePicker picker_{skin_};
    ui::Controls ctl_{};

    // meter state
    ui::Live live_, shown_;
    int inHoldT_ = 0, outHoldT_ = 0;
    float inRaw_ = -120, outRaw_ = -120;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PulseNS1Editor)
};
