// PulseNS1 UI: shared controls + a switchable "theme" (skin) that draws them.
// Every control is bound to a plug-in parameter; themes only decide where the
// controls sit and how they look. Four themes ship (A..D), from the HTML mock-ups:
//   A  Vintage console   (rotary knobs)
//   B  Dark glass        (faders)
//   C  Cream studio      (faders)
//   D  Neon holo         (glowing ring dials + faders)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "BinaryData.h"

namespace ui {

// ---------------------------------------------------------------- fonts
struct Fonts {
    juce::Typeface::Ptr barlowSemi, barlowBold, mono, monoMed, kr, krSemi, interLight, inter, interMed;
    static Fonts& get() {
        static Fonts f;
        return f;
    }
    // CSS px -> JUCE point height; CSS letter-spacing (em) -> kerning factor.
    static juce::Font make(juce::Typeface::Ptr t, float px, float spacingEm = 0.0f) {
        return juce::Font(juce::FontOptions(t).withPointHeight(px).withKerningFactor(spacingEm));
    }
    juce::Font label(float px, float sp = 0.1f) const { return make(barlowSemi, px, sp); }
    juce::Font labelBold(float px, float sp = 0.1f) const { return make(barlowBold, px, sp); }
    juce::Font monoF(float px, float sp = 0.0f) const { return make(mono, px, sp); }
    juce::Font monoMedF(float px, float sp = 0.0f) const { return make(monoMed, px, sp); }
    juce::Font krF(float px, float sp = 0.0f) const { return make(kr, px, sp); }
    juce::Font krSemiF(float px, float sp = 0.0f) const { return make(krSemi, px, sp); }
    juce::Font interLightF(float px, float sp = 0.0f) const { return make(interLight, px, sp); }
    juce::Font interF(float px, float sp = 0.0f) const { return make(inter, px, sp); }
    juce::Font interMedF(float px, float sp = 0.0f) const { return make(interMed, px, sp); }

private:
    Fonts() {
        auto load = [](const char* d, int n) { return juce::Typeface::createSystemTypefaceFor(d, (size_t)n); };
        using namespace BinaryData;
        barlowSemi = load(BarlowCondensedSemiBold_ttf, BarlowCondensedSemiBold_ttfSize);
        barlowBold = load(BarlowCondensedBold_ttf, BarlowCondensedBold_ttfSize);
        mono = load(IBMPlexMonoRegular_ttf, IBMPlexMonoRegular_ttfSize);
        monoMed = load(IBMPlexMonoMedium_ttf, IBMPlexMonoMedium_ttfSize);
        kr = load(IBMPlexSansKRRegular_ttf, IBMPlexSansKRRegular_ttfSize);
        krSemi = load(IBMPlexSansKRSemiBold_ttf, IBMPlexSansKRSemiBold_ttfSize);
        interLight = load(InterLight_ttf, InterLight_ttfSize);
        inter = load(InterRegular_ttf, InterRegular_ttfSize);
        interMed = load(InterMedium_ttf, InterMedium_ttfSize);
    }
};

// ---------------------------------------------------------------- drawing helpers
juce::String kr(const char* utf8);
juce::Image& noiseTexture();
void fillNoise(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base);
void text(juce::Graphics& g, const juce::String& s, const juce::Font& f, juce::Colour c,
          juce::Rectangle<float> r, juce::Justification j, juce::Colour shadow = {}, float shadowDy = 1.0f);
void glowText(juce::Graphics& g, const juce::String& s, const juce::Font& f, juce::Colour c,
              juce::Rectangle<float> r, juce::Justification j, float glowAlpha, float spread = 1.5f);
void brushedBar(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom);
void screw(juce::Graphics& g, juce::Point<float> c, float angleDeg);
void glow(juce::Graphics& g, const juce::Path& p, juce::Colour c, int radius);
void arc(juce::Graphics& g, juce::Rectangle<float> b, float a0, float a1, float thick);
float textWidth(const juce::Font& f, const juce::String& s);
// Value + smaller unit, sharing a baseline at `baseline`. Returns total width.
float valueWithUnit(juce::Graphics& g, const juce::String& v, const juce::Font& vf, juce::Colour vc,
                    const juce::String& u, const juce::Font& uf, juce::Colour uc, juce::Rectangle<float> r,
                    juce::Justification j, float gap, float baseline, float glowAlpha = 0.0f);
juce::String fmt(float v, int decimals);

// ---------------------------------------------------------------- live data for meters
constexpr int kBands = 32;
struct Live {
    float bands[kBands] = {};          // band gains 0..1
    float inDb = -120, outDb = -120;   // peak-held levels
    float nr = 0, nrMax = 30, click = 0, breath = 0, open = 0, vad = 0;
    double sampleRate = 0;
    int latency = 0;                   // samples
    juce::String rateText() const;     // "48 kHz"
    juce::String latencyText() const;  // "0.0 ms"
};

class Theme;
struct Skin { Theme* theme = nullptr; };

// ---------------------------------------------------------------- controls

enum Ctl { kReduction = 0, kClickRed, kClickThr, kBreathLvl, kMix, kNumCtl };

// Knob / fader / ring dial bound to a parameter. Theme chooses the style and draws it.
class Knob : public juce::Slider {
public:
    Knob(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, int ctl);
    void paint(juce::Graphics&) override;
    juce::RangedAudioParameter& param;
    const int ctl;
private:
    Skin& skin_;
    juce::AudioProcessorValueTreeState::SliderAttachment attach_;
};

// Value display. Click to type a value (Enter = apply, Esc = cancel).
// Accepts "18", "+18", "18 dB", "-30dBFS", "75%", "12,5".
class Readout : public juce::Component, public juce::SettableTooltipClient,
                private juce::Slider::Listener, private juce::TextEditor::Listener {
public:
    // displaySign -1: shown negated (Breath Level is "dB below speech").
    Readout(Skin& s, Knob& k, juce::String unit, int decimals, float displaySign = 1.0f);
    ~Readout() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    juce::String valueText(bool withPlus = false) const;
    const juce::String& unit() const { return unit_; }
    int ctl() const { return knob_.ctl; }
    bool editing() const { return editor_ != nullptr; }
    static bool parse(const juce::String& s, float displaySign, double& out);

    void beginEdit();
    void commit();
    void cancel();
    juce::TextEditor* editor() { return editor_.get(); }

private:
    void sliderValueChanged(juce::Slider*) override { repaint(); }
    void textEditorReturnKeyPressed(juce::TextEditor&) override { commit(); }
    void textEditorEscapeKeyPressed(juce::TextEditor&) override { cancel(); }
    void textEditorFocusLost(juce::TextEditor&) override { commit(); }

    Skin& skin_;
    Knob& knob_;
    juce::String unit_;
    int decimals_;
    float sign_;
    std::unique_ptr<juce::TextEditor> editor_;
};

// Latching key bound to a bool parameter (Breath Control, Bypass).
class Key : public juce::Button {
public:
    enum Kind { Breath, Bypass };
    Key(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, Kind k, juce::String caption);
    void paintButton(juce::Graphics&, bool over, bool down) override;
    const Kind kind;
private:
    Skin& skin_;
    juce::AudioProcessorValueTreeState::ButtonAttachment attach_;
};

// Two-way selector bound to a choice parameter (latency mode).
class Selector : public juce::Component, public juce::SettableTooltipClient, private juce::Timer {
public:
    Selector(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    int index() const { return index_; }
    float thumb() const { return thumb_; }
private:
    void timerCallback() override;
    Skin& skin_;
    int index_ = 0;
    float thumb_ = 0.0f;
    juce::ParameterAttachment attach_;
};

// A | B | C | D theme switch.
class ThemePicker : public juce::Component, public juce::TooltipClient {
public:
    explicit ThemePicker(Skin& s) : skin_(s) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { setHover(segAt(e.x)); }
    void mouseExit(const juce::MouseEvent&) override { setHover(-1); }
    juce::String getTooltip() override;
    int segAt(int x) const { return juce::jlimit(0, 3, x * 4 / juce::jmax(1, getWidth())); }
    int current = 0, hover = -1;
    std::function<void(int)> onPick;
    static juce::String nameOf(int i);
private:
    void setHover(int h) { if (h != hover) { hover = h; repaint(); } }
    Skin& skin_;
};

// All controls, owned by the editor; themes position and style them.
struct Controls {
    Knob* knob[kNumCtl];
    Readout* read[kNumCtl];
    Key* breath;
    Key* bypass;
    Selector* latency;
    ThemePicker* picker;
};

// ---------------------------------------------------------------- theme interface
class Theme {
public:
    virtual ~Theme() = default;
    virtual juce::Point<int> size() const = 0;
    virtual void layout(Controls&) = 0;
    virtual void paintBackground(juce::Graphics&, const Live&) = 0;
    virtual void paintLive(juce::Graphics&, const Live&) = 0;
    virtual juce::Rectangle<int> liveArea() const = 0;
    virtual juce::Colour windowColour() const = 0;

    virtual void drawKnob(juce::Graphics&, Knob&) = 0;
    virtual int faderInset() const { return 7; } // horizontal faders: thumb half-width
    virtual void drawReadout(juce::Graphics&, Readout&, bool hover) = 0;
    virtual void styleEditor(juce::TextEditor&, Readout&) = 0;
    virtual void drawKey(juce::Graphics&, Key&, bool on, bool over, bool down) = 0;
    virtual void drawSelector(juce::Graphics&, Selector&) = 0;
    virtual bool selectorToggles() const { return false; } // click anywhere flips
    virtual void drawPicker(juce::Graphics&, ThemePicker&) = 0;
};

std::unique_ptr<Theme> makeVintage();
std::unique_ptr<Theme> makeGlass();
std::unique_ptr<Theme> makeCream();
std::unique_ptr<Theme> makeNeon();
inline std::unique_ptr<Theme> makeTheme(int i) {
    switch (i) {
    case 1: return makeGlass();
    case 2: return makeCream();
    case 3: return makeNeon();
    default: return makeVintage();
    }
}
constexpr int kNumThemes = 4;

// Look & feel that lets themes set the fader thumb inset.
class SkinLookAndFeel : public juce::LookAndFeel_V4 {
public:
    explicit SkinLookAndFeel(Skin& s) : skin_(s) {}
    int getSliderThumbRadius(juce::Slider& s) override {
        return s.isHorizontal() && skin_.theme ? skin_.theme->faderInset() : LookAndFeel_V4::getSliderThumbRadius(s);
    }
    juce::Font getPopupMenuFont() override { return Fonts::get().krF(13.0f); }
private:
    Skin& skin_;
};

} // namespace ui
