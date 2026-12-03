// Theme B: modern dark glass. Cards with faders; layout follows the 4-theme mock-up (720 wide).
#include "ConsoleUI.h"

namespace ui {
namespace {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Justification;
using juce::Rectangle;

const Colour cText{0xffe9eaee}, cNm{0xff8b93a3}, cBig{0xffeef6ff}, cUnit{0xff6f7889}, cSub{0xff7b8290};
const Colour cCyan{0xff4fd3ff}, cViolet{0xff7b8bff}, cVal{0xffc9d4e6};

constexpr float kCardX[3] = {23, 251, 479};
constexpr float kCardW = 218;
constexpr float kRow1 = 71, kRow2 = 180, kCardH = 95;
const Rectangle<float> kSpec{23, 289, 674, 96};
constexpr float kMetY[3] = {399, 421, 443};

void card(Graphics& g, Rectangle<float> r) {
    g.setColour(Colours::white.withAlpha(0.035f));
    g.fillRoundedRectangle(r, 12.0f);
    g.setColour(Colours::white.withAlpha(0.07f));
    g.drawRoundedRectangle(r.reduced(0.5f), 12.0f, 1.0f);
}

ColourGradient hgrad(Colour a, Colour b, Rectangle<float> r) {
    return ColourGradient(a, r.getX(), 0, b, r.getRight(), 0, false);
}

class Glass : public Theme {
public:
    juce::Point<int> size() const override { return {720, 534}; }
    Colour windowColour() const override { return Colour(0xff111318); }
    juce::Rectangle<int> liveArea() const override { return {20, 286, 680, 176}; }
    int faderInset() const override { return 7; }

    void layout(Controls& c) override {
        const Rectangle<int> cells[5] = {
            {(int)kCardX[0], (int)kRow1, (int)kCardW, (int)kCardH}, {(int)kCardX[1], (int)kRow1, (int)kCardW, (int)kCardH},
            {(int)kCardX[2], (int)kRow1, (int)kCardW, (int)kCardH}, {(int)kCardX[0], (int)kRow2, (int)kCardW, (int)kCardH},
            {(int)kCardX[1], (int)kRow2, (int)kCardW, (int)kCardH}};
        for (int i = 0; i < kNumCtl; ++i) {
            const auto r = cells[i];
            c.knob[i]->setSliderStyle(juce::Slider::LinearHorizontal);
            c.knob[i]->setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            c.knob[i]->setBounds(r.getX() + 14 - 7, r.getY() + 66, 190 + 14, 22); // track y = row + 76
            c.read[i]->setBounds(r.getX() + 10, r.getY() + 32, 150, 31);
        }
        c.breath->setBounds((int)(kCardX[0] + kCardW) - 14 - 40, (int)kRow2 + 10, 40, 22);
        c.latency->setBounds((int)kCardX[2] + 14, (int)kRow2 + 38, 190, 30);
        c.bypass->setBounds(23, 477, 92, 34);
        c.picker->setBounds(589, 25, 108, 26);
    }

    void paintBackground(Graphics& g, const Live& live) override {
        const auto& F = Fonts::get();
        const Rectangle<float> all(0, 0, 720, 534);
        ColourGradient bg(Colour(0xff1a1c22), 0, 0, Colour(0xff0e1014), 300, 820, false);
        bg.addColour(0.6, Colour(0xff111318));
        g.setGradientFill(bg);
        g.fillRect(all);
        g.setColour(Colours::white.withAlpha(0.07f));
        g.fillRect(1.0f, 0.0f, 718.0f, 1.0f);
        g.setColour(Colours::white.withAlpha(0.08f));
        g.drawRect(all, 1.0f);

        // header
        {
            Rectangle<float> logo(23, 23, 30, 30);
            juce::Path p;
            p.addRoundedRectangle(logo, 9.0f);
            glow(g, p, Colour(0x736ee7ff), 18);
            g.setGradientFill(ColourGradient(Colour(0xff7ef0ff), logo.getX(), logo.getY(), Colour(0xff4f7bff), logo.getRight(),
                                             logo.getBottom(), false));
            g.fillPath(p);
            text(g, "PulseNS1", F.interMedF(14.0f, 0.02f), cText, {63, 28, 160, 20}, Justification::centredLeft);
            text(g, "NOISE SUPPRESSOR", F.interF(11.0f, 0.06f), cSub, {380, 29, 196, 16}, Justification::centredRight);
        }

        const char* nm[6] = {"Noise Reduction", "Click Reduction", "Click Threshold", "Breath Level", "Mix", "Latency"};
        for (int i = 0; i < 6; ++i) {
            const Rectangle<float> r(kCardX[i % 3], i < 3 ? kRow1 : kRow2, kCardW, kCardH);
            card(g, r);
            text(g, nm[i], F.interF(11.0f, 0.04f), cNm, {r.getX() + 14, r.getY() + 13, 150, 14}, Justification::centredLeft);
            if (i < 5) { // empty fader track
                g.setColour(Colours::white.withAlpha(0.08f));
                g.fillRoundedRectangle(r.getX() + 14, r.getY() + 74, 190, 6, 3.0f);
            }
        }
        text(g, kr("0 ms: 모니터링 · 5 ms: 더 정확한 클릭 분류"), F.krF(10.0f), cUnit,
             {kCardX[2] + 14, kRow2 + 72, 196, 14}, Justification::centredLeft);

        // spectrum panel
        g.setColour(Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(kSpec, 12.0f);
        g.setColour(Colours::white.withAlpha(0.06f));
        g.drawRoundedRectangle(kSpec.reduced(0.5f), 12.0f, 1.0f);

        // meters
        const char* mn[6] = {"Input", "Output", "Noise red", "Click", "Breath", "Voice"};
        for (int i = 0; i < 6; ++i) {
            const float x = i % 2 == 0 ? 23.0f : 369.0f, y = kMetY[i / 2];
            text(g, mn[i], F.interF(11.0f), cNm, {x, y, 60, 14}, Justification::centredLeft);
            g.setColour(Colours::white.withAlpha(0.07f));
            g.fillRoundedRectangle(x + 64, y + 4.5f, 204, 5, 2.5f);
        }

        text(g, kr("v" JucePlugin_VersionString "  ·  ") + live.rateText() + kr("  ·  Latency ") + live.latencyText(),
             F.interF(10.5f, 0.02f), cUnit, {300, 486, 397, 16}, Justification::centredRight);
    }

    void paintLive(Graphics& g, const Live& L) override {
        // band gains: 32 gradient bars, -48..0 dB
        const float x0 = kSpec.getX() + 13, x1 = kSpec.getRight() - 13, bottom = kSpec.getBottom() - 11, top = kSpec.getY() + 12;
        const float gap = 3.0f, bw = (x1 - x0 - gap * (kBands - 1)) / kBands;
        for (int b = 0; b < kBands; ++b) {
            const float db = 20.0f * std::log10(juce::jmax(L.bands[b], 1e-4f));
            const float h = juce::jmax(2.0f, (bottom - top) * juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f));
            const Rectangle<float> r(x0 + (float)b * (bw + gap), bottom - h, bw, h);
            g.setGradientFill(ColourGradient(cViolet.withAlpha(0.85f), 0, top, Colour(0xff3fd6ff).withAlpha(0.85f), 0, bottom, false));
            juce::Path p;
            p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 2.0f, 2.0f, true, true, false, false);
            g.fillPath(p);
        }

        auto lvl = [](float db) { return (db + 60.0f) / 60.0f; };
        const float fr[6] = {lvl(L.inDb), lvl(L.outDb), L.nr / L.nrMax, -L.click / 24.0f, -L.breath / 24.0f, L.vad};
        const juce::String vv[6] = {fmt(juce::jmax(L.inDb, -99.9f), 1), fmt(juce::jmax(L.outDb, -99.9f), 1), fmt(L.nr, 1),
                                    fmt(L.click, 1), fmt(L.breath, 1), juce::String(juce::roundToInt(L.vad * 100)) + "%"};
        const auto& F = Fonts::get();
        for (int i = 0; i < 6; ++i) {
            const float x = i % 2 == 0 ? 23.0f : 369.0f, y = kMetY[i / 2];
            const Rectangle<float> t(x + 64, y + 4.5f, 204, 5);
            const auto f = t.withWidth(juce::jmax(5.0f, t.getWidth() * juce::jlimit(0.0f, 1.0f, fr[i])));
            g.setGradientFill(hgrad(Colour(0xff3fd6ff), cViolet, t));
            g.fillRoundedRectangle(f, 2.5f);
            text(g, vv[i], F.monoF(10.0f), cVal, {x + 270, y, 58, 14}, Justification::centredRight);
        }
    }

    void drawKnob(Graphics& g, Knob& s) override {
        const auto b = s.getLocalBounds().toFloat();
        const float cy = b.getCentreY(), x0 = (float)faderInset(), x1 = b.getWidth() - (float)faderInset();
        const float x = (float)s.getPositionOfValue(s.getValue());
        const Rectangle<float> fill(x0, cy - 3, juce::jmax(0.0f, x - x0), 6);
        if (fill.getWidth() > 0.5f) {
            juce::Path p;
            p.addRoundedRectangle(fill, 3.0f);
            glow(g, p, cCyan.withAlpha(0.45f), 8);
            g.setGradientFill(ColourGradient(cCyan, x0, 0, cViolet, x1, 0, false));
            g.fillPath(p);
        }
        const bool hot = s.isMouseOverOrDragging();
        Rectangle<float> kn(x - 7, cy - 7, 14, 14);
        g.setColour(cCyan.withAlpha(hot ? 0.22f : 0.12f));
        g.fillEllipse(kn.expanded(4));
        juce::Path kp;
        kp.addEllipse(kn);
        juce::DropShadow(Colours::black.withAlpha(0.6f), 6, {0, 2}).drawForPath(g, kp);
        g.setColour(Colour(0xfff2f7ff));
        g.fillEllipse(kn);
    }

    void drawReadout(Graphics& g, Readout& r, bool hover) override {
        const auto b = r.getLocalBounds().toFloat();
        if (hover) {
            g.setColour(Colours::white.withAlpha(0.05f));
            g.fillRoundedRectangle(b, 6.0f);
        }
        if (r.editing()) return;
        const auto& F = Fonts::get();
        valueWithUnit(g, r.valueText(), F.interLightF(23.0f, -0.01f), cBig, r.unit(), F.interF(11.0f), cUnit,
                      b.withTrimmedLeft(4), Justification::left, 3.0f, 24.0f);
    }

    void styleEditor(juce::TextEditor& ed, Readout&) override {
        ed.setFont(Fonts::get().interLightF(22.0f));
        ed.setJustification(Justification::centredLeft);
        ed.setColour(juce::TextEditor::backgroundColourId, Colour(0xff161a22));
        ed.setColour(juce::TextEditor::textColourId, cBig);
        ed.setColour(juce::TextEditor::highlightColourId, cCyan.withAlpha(0.35f));
        ed.setColour(juce::TextEditor::highlightedTextColourId, Colours::white);
        ed.setColour(juce::CaretComponent::caretColourId, cCyan);
        ed.setColour(juce::TextEditor::outlineColourId, cCyan.withAlpha(0.5f));
        ed.setColour(juce::TextEditor::focusedOutlineColourId, cCyan.withAlpha(0.8f));
        ed.setIndents(4, 2);
    }

    void drawKey(Graphics& g, Key& k, bool on, bool over, bool down) override {
        auto r = k.getLocalBounds().toFloat();
        const auto& F = Fonts::get();
        if (k.kind == Key::Breath) { // toggle switch 40 x 22
            if (on) {
                juce::Path p;
                p.addRoundedRectangle(r, 11.0f);
                glow(g, p, Colour(0x6650c8ff), 10);
                g.setGradientFill(hgrad(Colour(0xff39c6f0), Colour(0xff6c8bff), r));
                g.fillPath(p);
            } else {
                g.setColour(Colour(over ? 0xff333947 : 0xff2a2f3a));
                g.fillRoundedRectangle(r, 11.0f);
            }
            g.setColour(on ? Colours::white : cNm);
            g.fillEllipse(on ? r.getRight() - 19 : r.getX() + 3, r.getY() + 3, 16, 16);
            return;
        }
        r = r.reduced(0.5f);
        if (down) r = r.translated(0, 1);
        if (on) {
            juce::Path p;
            p.addRoundedRectangle(r, 10.0f);
            glow(g, p, Colour(0x4d5ac8ff), 14);
            g.setGradientFill(ColourGradient(Colour(0xff8ff0ff), r.getX(), r.getY(), Colour(0xff8fa4ff), r.getRight(), r.getBottom(), false));
            g.fillPath(p);
            text(g, "Bypassed", F.interMedF(12.0f), Colour(0xff0b1017), r, Justification::centred);
        } else {
            if (over) {
                g.setColour(Colours::white.withAlpha(0.04f));
                g.fillRoundedRectangle(r, 10.0f);
            }
            g.setColour(Colours::white.withAlpha(over ? 0.22f : 0.14f));
            g.drawRoundedRectangle(r, 10.0f, 1.0f);
            text(g, "Bypass", F.interMedF(12.0f), Colour(0xffaab3c4), r, Justification::centred);
        }
    }

    static void seg(Graphics& g, Rectangle<float> r, int n, float thumb, int index, int hover,
                    const std::function<juce::String(int)>& label, const juce::Font& f) {
        g.setColour(Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(r, 9.0f);
        const auto in = r.reduced(3.0f);
        const float w = (in.getWidth() - 2.0f * (float)(n - 1)) / (float)n;
        g.setColour(Colours::white.withAlpha(0.1f));
        g.fillRoundedRectangle(in.getX() + thumb * (w + 2.0f), in.getY(), w, in.getHeight(), 6.0f);
        for (int i = 0; i < n; ++i)
            text(g, label(i), f, i == index ? Colour(0xffdce6f6) : i == hover ? Colour(0xffaab3c4) : Colour(0xff7f8797),
                 {in.getX() + (float)i * (w + 2.0f), in.getY(), w, in.getHeight()}, Justification::centred);
    }

    void drawSelector(Graphics& g, Selector& s) override {
        seg(g, s.getLocalBounds().toFloat(), 2, s.thumb(), s.index(), -1,
            [](int i) { return juce::String(i == 0 ? "Zero  0 ms" : "Low  5 ms"); }, Fonts::get().interF(10.5f));
    }

    void drawPicker(Graphics& g, ThemePicker& p) override {
        seg(g, p.getLocalBounds().toFloat(), 4, (float)p.current, p.current, p.hover,
            [](int i) { return juce::String::charToString((juce::juce_wchar)('A' + i)); }, Fonts::get().interMedF(11.0f));
    }
};

} // namespace

std::unique_ptr<Theme> makeGlass() { return std::make_unique<Glass>(); }

} // namespace ui
