// Theme C: cream studio. Paper-like panel, thin faders with square orange thumbs (700 wide).
#include "ConsoleUI.h"

namespace ui {
namespace {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::Graphics;
using juce::Justification;
using juce::Rectangle;

const Colour cBg{0xfff3ede2}, cInk{0xff26221d}, cBorder{0xffe0d6c5}, cRule{0xffd9cebb}, cRule2{0xffe3d9c8};
const Colour cLabel{0xff8b8175}, cVal{0xff2b2620}, cUnit{0xff9e9384}, cTrack{0xffded3c0}, cOrange{0xffc96f2e};
const Colour cBar{0xffc9bda9}, cMet{0xff6f665c}, cVV{0xff3b352d};

constexpr float kColX[3] = {29, 253, 477};
constexpr float kRowY[2] = {81, 165};
constexpr float kMetY[3] = {431, 452, 473};
const Rectangle<float> kSpec{29, 329, 642, 86};

class Cream : public Theme {
public:
    juce::Point<int> size() const override { return {700, 573}; }
    Colour windowColour() const override { return cBg; }
    juce::Rectangle<int> liveArea() const override { return {26, 330, 648, 160}; }
    int faderInset() const override { return 6; }

    void layout(Controls& c) override {
        for (int i = 0; i < kNumCtl; ++i) {
            const float x = kColX[i % 3], y = kRowY[i / 3];
            c.knob[i]->setSliderStyle(juce::Slider::LinearHorizontal);
            c.knob[i]->setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            c.knob[i]->setBounds((int)x - 6, (int)y + 47, 194 + 12, 20); // track centre = y + 57
            c.read[i]->setBounds((int)x - 3, (int)y + 15, 160, 30);
        }
        c.breath->setBounds(195, 250, 230, 22);
        c.latency->setBounds(195, 292, 172, 25);
        c.bypass->setBounds(577, 520, 94, 32);
        c.picker->setBounds(575, 27, 96, 22);
    }

    void paintBackground(Graphics& g, const Live& live) override {
        const auto& F = Fonts::get();
        g.fillAll(cBg);
        g.setColour(cBorder);
        g.drawRect(0, 0, 700, 573, 1);

        text(g, "PULSE NS-1", F.label(19.0f, 0.22f), cInk, {29, 26, 200, 26}, Justification::centredLeft);
        text(g, kr("NOISE SUPPRESSION  \xc2\xb7  ") + live.rateText(), F.interF(11.0f, 0.08f), cLabel, {300, 33, 262, 16},
             Justification::centredRight);
        g.setColour(cRule);
        g.fillRect(29.0f, 63.0f, 642.0f, 1.0f);

        const char* lb[5] = {"NOISE REDUCTION", "CLICK REDUCTION", "CLICK THRESHOLD", "BREATH LEVEL", "MIX"};
        for (int i = 0; i < kNumCtl; ++i) {
            const float x = kColX[i % 3], y = kRowY[i / 3];
            text(g, lb[i], F.interF(10.5f, 0.12f), cLabel, {x, y, 194, 13}, Justification::centredLeft);
            g.setColour(cTrack);
            g.fillRect(x, y + 56, 194.0f, 2.0f);
        }
        text(g, kr("호흡은 말소리보다 이만큼 아래로"), F.krF(10.0f), cUnit, {kColX[2], kRowY[1] + 2, 194, 14},
             Justification::centredLeft);
        text(g, kr("원음 / 처리음 비율"), F.krF(10.0f), cUnit, {kColX[2], kRowY[1] + 20, 194, 14}, Justification::centredLeft);

        g.setColour(cRule2);
        g.fillRect(29.0f, 241.0f, 642.0f, 1.0f);
        g.fillRect(29.0f, 281.0f, 642.0f, 1.0f);
        text(g, "BREATH CONTROL", F.interF(11.0f, 0.08f), cLabel, {29, 254, 150, 14}, Justification::centredLeft);
        text(g, "LATENCY MODE", F.interF(11.0f, 0.08f), cLabel, {29, 297, 150, 14}, Justification::centredLeft);
        text(g, kr("0 ms = 모니터링용 / 5 ms = 클릭 판별 여유"), F.krF(10.0f), cUnit, {385, 297, 286, 14},
             Justification::centredLeft);

        g.setColour(cTrack);
        g.fillRect(kSpec.getX(), kSpec.getY(), kSpec.getWidth(), 1.0f);
        g.fillRect(kSpec.getX(), kSpec.getBottom(), kSpec.getWidth(), 1.0f);

        const char* mn[6] = {"Input", "Output", "Noise reduction", "Click", "Breath", "Voice (VAD)"};
        for (int i = 0; i < 6; ++i) {
            const float x = i % 2 == 0 ? 29.0f : 365.0f, y = kMetY[i / 2];
            text(g, mn[i], F.interF(11.0f), cMet, {x, y, 92, 14}, Justification::centredLeft);
            g.setColour(cRule2);
            g.fillRect(x + 92, y + 5.5f, 148.0f, 3.0f);
        }

        g.setColour(cRule);
        g.fillRect(29.0f, 505.0f, 642.0f, 1.0f);
        text(g, kr("PULSE NS-1 \xc2\xb7 V" JucePlugin_VersionString " \xc2\xb7 LATENCY ") + live.latencyText().toUpperCase(),
             F.interF(10.5f, 0.12f), Colour(0xffa09585), {29, 528, 400, 16}, Justification::centredLeft);
    }

    void paintLive(Graphics& g, const Live& L) override {
        const float x0 = kSpec.getX(), x1 = kSpec.getRight(), bottom = kSpec.getBottom() - 10, top = kSpec.getY() + 10;
        const float gap = 2.0f, bw = (x1 - x0 - gap * (kBands - 1)) / kBands;
        for (int b = 0; b < kBands; ++b) {
            const float db = 20.0f * std::log10(juce::jmax(L.bands[b], 1e-4f));
            const float h = juce::jmax(2.0f, (bottom - top) * juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f));
            g.setColour(db < -6.0f ? cOrange : cBar); // orange = band being reduced
            g.fillRoundedRectangle(x0 + (float)b * (bw + gap), bottom - h, bw, h, 1.0f);
        }
        auto lvl = [](float db) { return (db + 60.0f) / 60.0f; };
        const float fr[6] = {lvl(L.inDb), lvl(L.outDb), L.nr / L.nrMax, -L.click / 24.0f, -L.breath / 24.0f, L.vad};
        const juce::String vv[6] = {fmt(juce::jmax(L.inDb, -99.9f), 1) + " dB", fmt(juce::jmax(L.outDb, -99.9f), 1) + " dB",
                                    fmt(L.nr, 1) + " dB", fmt(L.click, 1) + " dB", fmt(L.breath, 1) + " dB",
                                    juce::String(juce::roundToInt(L.vad * 100)) + " %"};
        const auto& F = Fonts::get();
        for (int i = 0; i < 6; ++i) {
            const float x = i % 2 == 0 ? 29.0f : 365.0f, y = kMetY[i / 2];
            g.setColour(cVal);
            g.fillRect(x + 92, y + 5.5f, juce::jmax(4.0f, 148.0f * juce::jlimit(0.0f, 1.0f, fr[i])), 3.0f);
            text(g, vv[i], F.monoF(10.0f), cVV, {x + 246, y, 60, 14}, Justification::centredRight);
        }
    }

    void drawKnob(Graphics& g, Knob& s) override {
        const auto b = s.getLocalBounds().toFloat();
        const float cy = b.getCentreY(), x0 = (float)faderInset();
        const float x = (float)s.getPositionOfValue(s.getValue());
        g.setColour(cInk.withAlpha(0.55f));
        g.fillRect(x0, cy - 1, juce::jmax(0.0f, x - x0), 2.0f);
        const bool hot = s.isMouseOverOrDragging();
        Rectangle<float> th(x - 6, cy - 6, 12, 12);
        if (hot) {
            g.setColour(cOrange.withAlpha(0.18f));
            g.fillRoundedRectangle(th.expanded(3), 2.0f);
        }
        g.setColour(cOrange);
        g.fillRoundedRectangle(th, 1.0f);
    }

    void drawReadout(Graphics& g, Readout& r, bool hover) override {
        const auto b = r.getLocalBounds().toFloat();
        if (hover) {
            g.setColour(cOrange.withAlpha(0.08f));
            g.fillRoundedRectangle(b, 2.0f);
            g.setColour(cOrange.withAlpha(0.5f));
            g.fillRect(b.getX() + 3, b.getBottom() - 2, b.getWidth() - 6, 1.0f);
        }
        if (r.editing()) return;
        const auto& F = Fonts::get();
        valueWithUnit(g, r.valueText(), F.monoF(21.0f, -0.01f), cVal, r.unit(), F.interF(10.0f), cUnit,
                      b.withTrimmedLeft(3), Justification::left, 2.0f, 23.0f);
    }

    void styleEditor(juce::TextEditor& ed, Readout&) override {
        ed.setFont(Fonts::get().monoF(19.0f));
        ed.setJustification(Justification::centredLeft);
        ed.setColour(juce::TextEditor::backgroundColourId, Colour(0xfffbf7f0));
        ed.setColour(juce::TextEditor::textColourId, cVal);
        ed.setColour(juce::TextEditor::highlightColourId, cOrange.withAlpha(0.3f));
        ed.setColour(juce::TextEditor::highlightedTextColourId, cInk);
        ed.setColour(juce::CaretComponent::caretColourId, cOrange);
        ed.setColour(juce::TextEditor::outlineColourId, cOrange.withAlpha(0.6f));
        ed.setColour(juce::TextEditor::focusedOutlineColourId, cOrange);
        ed.setIndents(3, 3);
    }

    void drawKey(Graphics& g, Key& k, bool on, bool over, bool down) override {
        const auto& F = Fonts::get();
        auto r = k.getLocalBounds().toFloat();
        if (k.kind == Key::Breath) { // checkbox + caption
            Rectangle<float> box(r.getX() + 0.5f, r.getCentreY() - 8.5f, 17, 17);
            if (on) {
                g.setColour(cOrange);
                g.fillRoundedRectangle(box, 2.0f);
                juce::Path tick;
                tick.startNewSubPath(box.getX() + 4.5f, box.getCentreY() + 0.5f);
                tick.lineTo(box.getX() + 7.5f, box.getCentreY() + 3.5f);
                tick.lineTo(box.getRight() - 4.0f, box.getY() + 5.0f);
                g.setColour(Colours::white);
                g.strokePath(tick, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            } else {
                g.setColour(over ? cOrange.withAlpha(0.6f) : Colour(0xffbdb2a1));
                g.drawRoundedRectangle(box, 2.0f, 1.0f);
            }
            text(g, on ? kr("켜짐 — 큰 숨소리만 눌러 줌") : kr("꺼짐 — 숨소리 그대로"), F.krF(12.0f), cInk,
                 {box.getRight() + 22, r.getY(), 200, r.getHeight()}, Justification::centredLeft);
            return;
        }
        r = r.reduced(0.5f);
        if (down) r = r.translated(0, 1);
        if (on) {
            g.setColour(cOrange);
            g.fillRoundedRectangle(r, 2.0f);
            text(g, "BYPASSED", F.interF(11.0f, 0.14f), cBg, r, Justification::centred);
        } else {
            g.setColour(over ? cOrange.withAlpha(0.7f) : Colour(0xffc9bda9));
            g.drawRoundedRectangle(r, 2.0f, 1.0f);
            text(g, "BYPASS", F.interF(11.0f, 0.14f), cMet, r, Justification::centred);
        }
    }

    static void seg(Graphics& g, Rectangle<float> r, int n, int index, int hover,
                    const std::function<juce::String(int)>& label, const juce::Font& f) {
        const float w = r.getWidth() / (float)n;
        for (int i = 0; i < n; ++i) {
            const Rectangle<float> c(r.getX() + (float)i * w, r.getY(), w, r.getHeight());
            if (i == index) {
                g.setColour(cVal);
                g.fillRect(c);
            } else if (i == hover) {
                g.setColour(cOrange.withAlpha(0.08f));
                g.fillRect(c);
            }
            text(g, label(i), f, i == index ? cBg : cLabel, c, Justification::centred);
        }
        g.setColour(Colour(0xffc9bda9));
        g.drawRoundedRectangle(r.reduced(0.5f), 2.0f, 1.0f);
    }

    void drawSelector(Graphics& g, Selector& s) override {
        seg(g, s.getLocalBounds().toFloat(), 2, s.index(), -1,
            [](int i) { return juce::String(i == 0 ? "Zero (0 ms)" : "Low (5 ms)"); }, Fonts::get().interF(10.5f, 0.04f));
    }

    void drawPicker(Graphics& g, ThemePicker& p) override {
        seg(g, p.getLocalBounds().toFloat(), 4, p.current, p.hover,
            [](int i) { return juce::String::charToString((juce::juce_wchar)('A' + i)); }, Fonts::get().label(12.0f, 0.1f));
    }
};

} // namespace

std::unique_ptr<Theme> makeCream() { return std::make_unique<Cream>(); }

} // namespace ui
