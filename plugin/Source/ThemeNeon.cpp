// Theme D: neon holo. Digital ring dials whose light arc follows the value,
// thin glowing faders, chips (720 wide).
#include "ConsoleUI.h"

namespace ui {
namespace {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Justification;
using juce::Rectangle;

const Colour cCyan{0xff39e6ff}, cViolet{0xffb06bff}, cLabel{0xff7d74b8}, cSub{0xff6b5fa8}, cHead{0xffeaf2ff};
const Colour cVal{0xffbfe9ff}, cChipLb{0xff8f86cc}, cChipV{0xffdff6ff}, cDial{0xffeaf6ff};

constexpr float kDialCx[3] = {132, 360, 588};
constexpr float kDialCy = 108, kDialD = 92;
constexpr float kTrackX = 112, kTrackR = 609;
constexpr float kBarY[2] = {191, 213};       // breath level, mix (faders)
constexpr float kMeterY[2] = {396, 418};     // noise reduction, input (live)
constexpr float kChipY = 240, kChipH = 32, kChipW = 160, kChipGap = 10;
const Rectangle<float> kSpec{25, 288, 670, 92};
constexpr float kStartDeg = -140.0f, kSweepDeg = 280.0f;

Rectangle<float> chip(int i) { return {25 + (float)i * (kChipW + kChipGap), kChipY, kChipW, kChipH}; }

void chipFrame(Graphics& g, Rectangle<float> r, bool lit = false) {
    g.setColour(Colour(0xff5a46dc).withAlpha(lit ? 0.16f : 0.07f));
    g.fillRect(r);
    g.setColour(lit ? cCyan.withAlpha(0.55f) : Colour(0xff786edc).withAlpha(0.3f));
    g.drawRect(r, 1.0f);
}

void chipText(Graphics& g, Rectangle<float> r, const juce::String& label, const juce::String& value, bool glowV = false) {
    const auto& F = Fonts::get();
    text(g, label, F.monoF(9.0f, 0.16f), cChipLb, r.reduced(10, 0), Justification::centredLeft);
    glowText(g, value, F.monoMedF(11.0f, 0.04f), cChipV, r.reduced(10, 0), Justification::centredRight, glowV ? 0.8f : 0.0f);
}

class Neon : public Theme {
public:
    juce::Point<int> size() const override { return {720, 497}; }
    Colour windowColour() const override { return Colour(0xff08060f); }
    juce::Rectangle<int> liveArea() const override { return {20, 238, 680, 196}; }
    int faderInset() const override { return 5; }
    bool selectorToggles() const override { return true; }

    void layout(Controls& c) override {
        for (int i = 0; i < 3; ++i) {
            auto* k = c.knob[i];
            k->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k->setMouseDragSensitivity(240);
            k->setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
            const float pad = 10.0f;
            k->setBounds(Rectangle<float>(kDialCx[i] - kDialD * 0.5f - pad, kDialCy - kDialD * 0.5f - pad, kDialD + 2 * pad,
                                          kDialD + 2 * pad).toNearestInt());
            c.read[i]->setBounds((int)kDialCx[i] - 32, (int)kDialCy - 15, 64, 30);
        }
        for (int i = 0; i < 2; ++i) {
            auto* k = c.knob[3 + i];
            k->setSliderStyle(juce::Slider::LinearHorizontal);
            k->setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            k->setBounds((int)kTrackX - 5, (int)kBarY[i] - 4, (int)(kTrackR - kTrackX) + 10, 22);
            c.read[3 + i]->setBounds(617, (int)kBarY[i] - 3, 78, 20);
        }
        c.latency->setBounds(chip(0).toNearestInt());
        c.breath->setBounds(chip(1).toNearestInt());
        c.bypass->setBounds(25, 440, 96, 32);
        c.picker->setBounds(603, 20, 92, 22);
    }

    void paintBackground(Graphics& g, const Live& live) override {
        const auto& F = Fonts::get();
        const Rectangle<float> all(0, 0, 720, 497);
        ColourGradient bg(Colour(0xff14103a), 108, 0, Colour(0xff050409), 108 + 860, 0, true);
        bg.addColour(0.55, Colour(0xff08060f));
        g.setGradientFill(bg);
        g.fillRect(all);
        g.setColour(Colours::white.withAlpha(0.025f));
        for (float y = 0; y < 497; y += 3.0f) g.fillRect(0.0f, y, 720.0f, 1.0f);
        g.setColour(Colour(0xff8c78ff).withAlpha(0.28f));
        g.drawRect(all, 1.0f);

        glowText(g, "PULSENS1", F.monoMedF(13.0f, 0.42f), cHead, {25, 21, 220, 22}, Justification::centredLeft, 0.7f, 2.0f);
        text(g, "// NOISE SUPPRESSOR v" JucePlugin_VersionString, F.monoF(9.5f, 0.22f), cSub, {300, 23, 292, 18},
             Justification::centredRight);

        const char* dl[3] = {"NOISE RED", "CLICK RED", "THRESHOLD"};
        for (int i = 0; i < 3; ++i)
            text(g, dl[i], F.monoF(9.0f, 0.2f), cLabel, {kDialCx[i] - 80, 160, 160, 14}, Justification::centred);

        const char* bl[2] = {"BREATH LVL", "MIX"};
        for (int i = 0; i < 2; ++i) {
            text(g, bl[i], F.monoF(9.5f, 0.14f), cLabel, {25, kBarY[i], 90, 13}, Justification::centredLeft);
            g.setColour(Colour(0xff786edc).withAlpha(0.18f));
            g.fillRect(kTrackX, kBarY[i] + 5, kTrackR - kTrackX, 3.0f);
        }

        // static chips (latency + breath chips are controls)
        chipFrame(g, chip(2));
        chipText(g, chip(2), "BAND", "100 HZ-17.8 K");
        chipFrame(g, chip(3));
        text(g, "VAD", F.monoF(9.0f, 0.16f), cChipLb, chip(3).reduced(10, 0), Justification::centredLeft);

        const char* ml[2] = {"NOISE RED", "INPUT"};
        for (int i = 0; i < 2; ++i) {
            text(g, ml[i], F.monoF(9.5f, 0.14f), cLabel, {25, kMeterY[i], 90, 13}, Justification::centredLeft);
            g.setColour(Colour(0xff786edc).withAlpha(0.18f));
            g.fillRect(kTrackX, kMeterY[i] + 5, kTrackR - kTrackX, 3.0f);
        }

        text(g, live.rateText().toUpperCase() + "  /  LATENCY " + live.latencyText().toUpperCase(), F.monoF(9.5f, 0.18f),
             cSub, {300, 447, 395, 18}, Justification::centredRight);
    }

    void paintLive(Graphics& g, const Live& L) override {
        const auto& F = Fonts::get();
        // spectrum: gradient bars with glow
        const float gap = 3.0f, bw = (kSpec.getWidth() - gap * (kBands - 1)) / kBands;
        // Cheap glow (two translucent halos) instead of a blurred shadow: this is
        // repainted ~30x per second on the host's UI thread.
        juce::RectangleList<float> bars;
        for (int b = 0; b < kBands; ++b) {
            const float db = 20.0f * std::log10(juce::jmax(L.bands[b], 1e-4f));
            const float h = juce::jmax(2.0f, kSpec.getHeight() * juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f));
            bars.addWithoutMerging({kSpec.getX() + (float)b * (bw + gap), kSpec.getBottom() - h, bw, h});
        }
        for (auto [grow, alpha] : {std::pair{4.0f, 0.06f}, {2.0f, 0.10f}}) {
            g.setColour(Colour(0xff5abeff).withAlpha(alpha));
            for (auto& r : bars) g.fillRect(r.expanded(grow, grow).withBottom(kSpec.getBottom()));
        }
        g.setGradientFill(ColourGradient(cViolet.withAlpha(0.9f), 0, kSpec.getY(), cCyan.withAlpha(0.9f), 0, kSpec.getBottom(), false));
        for (auto& r : bars) g.fillRect(r);

        // live bars
        const float fr[2] = {L.nr / L.nrMax, (L.inDb + 60.0f) / 60.0f};
        const juce::String vv[2] = {fmt(L.nr, 1) + " DB", fmt(juce::jmax(L.inDb, -99.9f), 1) + " DB"};
        for (int i = 0; i < 2; ++i) {
            const float w = (kTrackR - kTrackX) * juce::jlimit(0.0f, 1.0f, fr[i]);
            neonFill(g, {kTrackX, kMeterY[i] + 4, juce::jmax(3.0f, w), 5});
            text(g, vv[i], F.monoF(10.0f, 0.06f), cVal, {600, kMeterY[i], 95, 13}, Justification::centredRight);
        }
        // VAD chip value
        glowText(g, juce::String(juce::roundToInt(L.vad * 100)) + " %", F.monoMedF(11.0f, 0.04f), cChipV,
                 chip(3).reduced(10, 0), Justification::centredRight, L.vad > 0.5f ? 0.8f : 0.0f);
    }

    static void neonFill(Graphics& g, Rectangle<float> r) {
        for (auto [grow, alpha] : {std::pair{4.0f, 0.08f}, {2.0f, 0.16f}}) {
            g.setColour(Colour(0xff5ac8ff).withAlpha(alpha));
            g.fillRoundedRectangle(r.expanded(grow), grow);
        }
        g.setGradientFill(ColourGradient(cCyan, r.getX(), 0, cViolet, kTrackR, 0, false));
        g.fillRect(r);
    }

    void drawKnob(Graphics& g, Knob& s) override {
        if (s.isHorizontal()) {
            const auto b = s.getLocalBounds().toFloat();
            const float x0 = (float)faderInset(), cy = b.getCentreY();
            const float x = (float)s.getPositionOfValue(s.getValue());
            juce::Path p;
            p.addRectangle(x0, cy - 2.5f, juce::jmax(2.0f, x - x0), 5.0f);
            glow(g, p, Colour(0xb35ac8ff), 8);
            g.setGradientFill(ColourGradient(cCyan, x0, 0, cViolet, b.getWidth() - x0, 0, false));
            g.fillPath(p);
            const bool hot = s.isMouseOverOrDragging();
            Rectangle<float> dot(x - 4.5f, cy - 4.5f, 9, 9);
            juce::Path dp;
            dp.addEllipse(dot);
            glow(g, dp, cCyan, hot ? 12 : 8);
            g.setColour(Colour(0xffeafcff));
            g.fillEllipse(dot);
            return;
        }

        // ring dial: dim full ring, lit arc from start to value, glowing tip
        const float pos = (float)s.valueToProportionOfLength(s.getValue());
        const auto c = s.getLocalBounds().toFloat().getCentre();
        const float R = kDialD * 0.5f, thick = 9.0f, rm = R - thick * 0.5f;
        const Rectangle<float> ringB(c.x - rm, c.y - rm, rm * 2, rm * 2);
        const float a0 = juce::degreesToRadians(kStartDeg), aEnd = juce::degreesToRadians(kStartDeg + kSweepDeg);
        const float aV = a0 + (aEnd - a0) * pos;

        g.setColour(Colours::white.withAlpha(0.06f));
        arc(g, ringB, 0.0f, juce::MathConstants<float>::twoPi, thick);
        g.setColour(Colours::white.withAlpha(0.05f));
        arc(g, ringB, a0, aEnd, thick); // usable range a touch brighter

        if (pos > 0.002f) {
            juce::Path lit;
            lit.addCentredArc(c.x, c.y, rm, rm, 0.0f, a0, aV, true);
            // halo: wider translucent strokes (cheaper than a blurred shadow while dragging)
            for (auto [w, alpha] : {std::pair{thick + 14.0f, 0.06f}, {thick + 8.0f, 0.10f}, {thick + 3.0f, 0.18f}}) {
                g.setColour(Colour(0xff46dcff).withAlpha(alpha));
                g.strokePath(lit, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            // light builds up along the arc: dim blue at the start, bright cyan at the tip
            const int n = juce::jmax(2, (int)(pos * 64.0f));
            for (int i = 0; i < n; ++i) {
                const float t0 = (float)i / (float)n, t1 = (float)(i + 1) / (float)n;
                const float b0 = a0 + (aV - a0) * t0, b1 = a0 + (aV - a0) * t1 + 0.01f;
                g.setColour(Colour(0xff2f6bff).interpolatedWith(cCyan, juce::jmin(1.0f, 0.25f + t0 * 0.9f)));
                arc(g, ringB, b0, b1, thick);
            }
        }
        // inner disc
        const float ri = R - thick;
        const Rectangle<float> inner(c.x - ri, c.y - ri, ri * 2, ri * 2);
        g.setColour(Colour(0xff080a12));
        g.fillEllipse(inner);
        ColourGradient ig(Colours::transparentBlack, c.x, c.y, Colour(0xff2878ff).withAlpha(0.22f), c.x + ri, c.y, true);
        ig.addColour(0.6, Colours::transparentBlack);
        g.setGradientFill(ig);
        g.fillEllipse(inner);
        // tip marker
        {
            const juce::Point<float> tip(c.x + rm * std::sin(aV), c.y - rm * std::cos(aV));
            Rectangle<float> dot(tip.x - 3.5f, tip.y - 3.5f, 7, 7);
            juce::Path dp;
            dp.addEllipse(dot);
            glow(g, dp, cCyan, s.isMouseOverOrDragging() ? 12 : 8);
            g.setColour(Colour(0xfff0fdff));
            g.fillEllipse(dot);
        }
    }

    void drawReadout(Graphics& g, Readout& r, bool hover) override {
        const auto b = r.getLocalBounds().toFloat();
        const auto& F = Fonts::get();
        const bool dial = r.ctl() <= kClickThr;
        if (hover) {
            g.setColour(cCyan.withAlpha(0.08f));
            g.fillRoundedRectangle(b, 3.0f);
            g.setColour(cCyan.withAlpha(0.35f));
            g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);
        }
        if (r.editing()) return;
        if (dial) {
            glowText(g, r.valueText(), F.monoF(14.0f), cDial, b.withHeight(19.0f).translated(0, 2), Justification::centred, 0.6f, 1.1f);
            text(g, r.unit().toUpperCase(), F.monoF(7.5f, 0.15f), cLabel, {b.getX(), 19.0f, b.getWidth(), 9.0f},
                 Justification::centred);
        } else {
            valueWithUnit(g, r.valueText(), F.monoF(10.0f, 0.06f), cVal, r.unit().toUpperCase(), F.monoF(10.0f, 0.06f), cVal,
                          b.withTrimmedRight(2), Justification::right, 5.0f, 13.5f);
        }
    }

    void styleEditor(juce::TextEditor& ed, Readout& r) override {
        const bool dial = r.ctl() <= kClickThr;
        ed.setFont(Fonts::get().monoF(dial ? 14.0f : 11.0f));
        ed.setJustification(dial ? Justification::centred : Justification::centredRight);
        ed.setColour(juce::TextEditor::backgroundColourId, Colour(0xff0b0a1c));
        ed.setColour(juce::TextEditor::textColourId, cDial);
        ed.setColour(juce::TextEditor::highlightColourId, cViolet.withAlpha(0.4f));
        ed.setColour(juce::TextEditor::highlightedTextColourId, Colours::white);
        ed.setColour(juce::CaretComponent::caretColourId, cCyan);
        ed.setColour(juce::TextEditor::outlineColourId, cCyan.withAlpha(0.5f));
        ed.setColour(juce::TextEditor::focusedOutlineColourId, cCyan);
        ed.setIndents(3, dial ? 6 : 3);
    }

    void drawKey(Graphics& g, Key& k, bool on, bool over, bool down) override {
        auto r = k.getLocalBounds().toFloat();
        if (k.kind == Key::Breath) {
            chipFrame(g, r.reduced(0.5f), on || over);
            chipText(g, r, "BREATH CTRL", on ? "ON" : "OFF", on);
            return;
        }
        r = r.reduced(0.5f);
        if (down) r = r.translated(0, 1);
        const auto f = Fonts::get().monoF(10.0f, 0.2f);
        if (on) {
            juce::Path p;
            p.addRectangle(r);
            glow(g, p, Colour(0x665abeff), 16);
            g.setGradientFill(ColourGradient(cCyan, r.getX(), 0, cViolet, r.getRight(), 0, false));
            g.fillPath(p);
            text(g, "BYPASSED", f, Colour(0xff0a1018), r, Justification::centred);
        } else {
            g.setColour(Colour(0xff8c78ff).withAlpha(over ? 0.7f : 0.4f));
            g.drawRect(r, 1.0f);
            text(g, "BYPASS", f, Colour(0xff9a91d6), r, Justification::centred);
        }
    }

    void drawSelector(Graphics& g, Selector& s) override {
        auto r = s.getLocalBounds().toFloat();
        chipFrame(g, r.reduced(0.5f), s.isMouseOver());
        chipText(g, r, "LATENCY", s.index() == 0 ? "0 MS" : "5 MS");
    }

    void drawPicker(Graphics& g, ThemePicker& p) override {
        const float w = (float)p.getWidth() / 4.0f;
        const auto f = Fonts::get().monoMedF(10.0f, 0.1f);
        for (int i = 0; i < 4; ++i) {
            const Rectangle<float> r((float)i * w + 1.5f, 0.5f, w - 3.0f, (float)p.getHeight() - 1.0f);
            const auto L = juce::String::charToString((juce::juce_wchar)('A' + i));
            if (i == p.current) {
                juce::Path pp;
                pp.addRectangle(r);
                glow(g, pp, Colour(0x595abeff), 10);
                g.setGradientFill(ColourGradient(cCyan, r.getX(), 0, cViolet, r.getRight(), 0, false));
                g.fillPath(pp);
                text(g, L, f, Colour(0xff0a1018), r, Justification::centred);
            } else {
                g.setColour(Colour(0xff8c78ff).withAlpha(i == p.hover ? 0.7f : 0.35f));
                g.drawRect(r, 1.0f);
                text(g, L, f, i == p.hover ? cChipV : Colour(0xff9a91d6), r, Justification::centred);
            }
        }
    }
};

} // namespace

std::unique_ptr<Theme> makeNeon() { return std::make_unique<Neon>(); }

} // namespace ui
