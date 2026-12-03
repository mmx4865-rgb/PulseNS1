// "Vintage console" look for PulseNS1, drawn natively with JUCE.
// Geometry follows the HTML mock-up (760 x 849 px), measured element by element.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "BinaryData.h"

namespace ui {

// ---------------------------------------------------------------- palette
namespace col {
inline const juce::Colour paint{0xff2e3a41}, paintDk{0xff1d252b}, paintLt{0xff43525b};
inline const juce::Colour well{0xff080c0e};
inline const juce::Colour ink{0xffebe7df}, inkDim{0xffa9a49b}, inkMute{0xff6b7378}, hint{0xff7f8b92};
inline const juce::Colour ivory{0xffebe1c8};
inline const juce::Colour alu1{0xffc1c5c8}, alu2{0xff8e9397}, aluInk{0xff1f252a};
inline const juce::Colour amber{0xfff8ac3d}, amberUnit{0xff8a6431};
inline const juce::Colour ledG{0xff7dff8a}, ledGOff{0xff12301a};
inline const juce::Colour ledA{0xffffc23d}, ledAOff{0xff3a2c10};
} // namespace col

// ---------------------------------------------------------------- fonts
struct Fonts {
    juce::Typeface::Ptr barlowSemi, barlowBold, mono, monoMed, kr, krSemi;
    static Fonts& get() {
        static Fonts f;
        return f;
    }
    // CSS px -> JUCE point height; CSS letter-spacing em -> kerning factor.
    static juce::Font make(juce::Typeface::Ptr t, float px, float spacingEm = 0.0f) {
        return juce::Font(juce::FontOptions(t).withPointHeight(px).withKerningFactor(spacingEm));
    }
    juce::Font label(float px, float sp = 0.1f) const { return make(barlowSemi, px, sp); }
    juce::Font labelBold(float px, float sp = 0.1f) const { return make(barlowBold, px, sp); }
    juce::Font monoF(float px, float sp = 0.0f) const { return make(mono, px, sp); }
    juce::Font krF(float px, float sp = 0.0f) const { return make(kr, px, sp); }
    juce::Font krSemiF(float px, float sp = 0.0f) const { return make(krSemi, px, sp); }

private:
    Fonts() {
        auto load = [](const char* d, int n) { return juce::Typeface::createSystemTypefaceFor(d, (size_t)n); };
        barlowSemi = load(BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
        barlowBold = load(BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
        mono = load(BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
        monoMed = load(BinaryData::IBMPlexMonoMedium_ttf, BinaryData::IBMPlexMonoMedium_ttfSize);
        kr = load(BinaryData::IBMPlexSansKRRegular_ttf, BinaryData::IBMPlexSansKRRegular_ttfSize);
        krSemi = load(BinaryData::IBMPlexSansKRSemiBold_ttf, BinaryData::IBMPlexSansKRSemiBold_ttfSize);
    }
};

// ---------------------------------------------------------------- drawing helpers
juce::Image& noiseTexture();
void fillNoise(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base);
void text(juce::Graphics& g, const juce::String& s, const juce::Font& f, juce::Colour c,
          juce::Rectangle<float> r, juce::Justification j, juce::Colour shadow = {}, float shadowDy = 1.0f);
void glowText(juce::Graphics& g, const juce::String& s, const juce::Font& f, juce::Colour c,
              juce::Rectangle<float> r, juce::Justification j, float glowAlpha);
void insetWell(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, float depth);
void brushedBar(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom);
void screw(juce::Graphics& g, juce::Point<float> c, float angleDeg);

// ---------------------------------------------------------------- look & feel
class ConsoleLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    juce::Font getPopupMenuFont() override { return Fonts::get().krF(13.0f); }
};

// ---------------------------------------------------------------- components

// Rotary knob bound to a parameter. Drag up/down, wheel, double-click = default.
class Knob : public juce::Slider {
public:
    Knob(juce::AudioProcessorValueTreeState& s, const juce::String& id);
    juce::RangedAudioParameter& param;
private:
    juce::AudioProcessorValueTreeState::SliderAttachment attach_;
};

// Amber numeric display under a knob. Click it to type a value
// (Enter = apply, Esc = cancel). Accepts "18", "+18", "18 dB", "-30dBFS".
class Readout : public juce::Component, public juce::SettableTooltipClient, private juce::Slider::Listener, private juce::TextEditor::Listener {
public:
    // displaySign: -1 shows the value negated (Breath Level is "dB below speech").
    Readout(Knob& k, juce::String unit, int decimals, bool showPlus, float displaySign = 1.0f);
    ~Readout() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    juce::String valueText() const;
    // Parses user text into a parameter value (exposed for tests).
    static bool parse(const juce::String& s, float displaySign, double& out);

    // Typing workflow (public so the UI test can drive it).
    void beginEdit();
    void commit();
    void cancel();
    juce::TextEditor* editor() { return editor_.get(); }

private:
    void sliderValueChanged(juce::Slider*) override { repaint(); }
    void textEditorReturnKeyPressed(juce::TextEditor&) override { commit(); }
    void textEditorEscapeKeyPressed(juce::TextEditor&) override { cancel(); }
    void textEditorFocusLost(juce::TextEditor&) override { commit(); }

    Knob& knob_;
    juce::String unit_;
    int decimals_;
    bool plus_;
    float sign_;
    std::unique_ptr<juce::TextEditor> editor_;
};

// Illuminated latching key (BREATH). Green when on.
class LampKey : public juce::Button {
public:
    LampKey(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String caption);
    void paintButton(juce::Graphics&, bool over, bool down) override;
private:
    juce::AudioProcessorValueTreeState::ButtonAttachment attach_;
};

// Large footer key (BYPASS). Grey; amber while engaged.
class BigKey : public juce::Button {
public:
    BigKey(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String caption);
    void paintButton(juce::Graphics&, bool over, bool down) override;
private:
    juce::AudioProcessorValueTreeState::ButtonAttachment attach_;
};

// Two-position slide switch for the latency mode.
class SlideSwitch : public juce::Component, private juce::Timer {
public:
    SlideSwitch(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::StringArray labels);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    juce::StringArray labels_;
    int index_ = 0;
    float thumb_ = 0.0f; // animated 0..1
    juce::ParameterAttachment attach_;
};

} // namespace ui
