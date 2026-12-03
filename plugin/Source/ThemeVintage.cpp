// Theme A: vintage console. Geometry measured from the first HTML mock-up (760 x 849).
#include "ConsoleUI.h"

namespace ui {
namespace {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Justification;
using juce::Rectangle;

namespace col {
const Colour paint{0xff2e3a41}, paintDk{0xff1d252b};
const Colour ink{0xffebe7df}, inkDim{0xffa9a49b}, inkMute{0xff6b7378}, hint{0xff7f8b92};
const Colour ivory{0xffebe1c8};
const Colour alu1{0xffc1c5c8}, alu2{0xff8e9397}, aluInk{0xff1f252a};
const Colour amber{0xfff8ac3d}, amberUnit{0xff8a6431};
const Colour ledG{0xff7dff8a}, ledGOff{0xff12301a};
const Colour ledA{0xffffc23d}, ledAOff{0xff3a2c10};
} // namespace col

const Rectangle<float> kSect[4] = {{37, 45, 686, 201}, {37, 258, 686, 166}, {37, 436, 686, 142}, {37, 590, 686, 198}};
const Rectangle<int> kKnob[5] = {{119, 82, 76, 76}, {342, 82, 76, 76}, {565, 82, 76, 76}, {261, 295, 62, 62}, {421, 295, 62, 62}};
const Rectangle<int> kRead[5] = {{109, 188, 96, 24}, {332, 188, 96, 24}, {555, 188, 96, 24}, {244, 387, 96, 24}, {404, 387, 96, 24}};
const Rectangle<float> kSpectrum{48, 461, 664, 104};
constexpr float kMeterY0 = 621, kMeterDy = 23;
constexpr int kKnobPad = 9; // room around the knob for the scale ticks
constexpr int kLedRows = 16;
constexpr float kLedX0 = 58, kLedX1 = 702, kLedGap = 3.0f, kLedBottom = 547;
constexpr float kLedW = (kLedX1 - kLedX0 - kLedGap * (kBands - 1)) / kBands;
inline Rectangle<float> ledSeg(int b, int j) {
    return {kLedX0 + (float)b * (kLedW + kLedGap), kLedBottom - (float)(j + 1) * 4.0f + 1.0f, kLedW, 3.0f};
}
inline bool ledAmber(int j) { return (float)j > kLedRows * 0.72f; }

class Vintage : public Theme {
public:
    juce::Point<int> size() const override { return {760, 849}; }
    Colour windowColour() const override { return Colour(0xff05070a); }
    juce::Rectangle<int> liveArea() const override { return {40, 455, 680, 330}; }

    void layout(Controls& c) override {
        for (int i = 0; i < kNumCtl; ++i) {
            c.knob[i]->setSliderStyle(juce::Slider::RotaryVerticalDrag);
            c.knob[i]->setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            c.knob[i]->setBounds(kKnob[i].expanded(kKnobPad));
            c.read[i]->setBounds(kRead[i]);
        }
        c.breath->setBounds(81, 295, 96, 33);
        c.latency->setBounds(550, 295, 148, 22);
        c.bypass->setBounds(635, 802, 84, 33);
        c.picker->setBounds(616, 6, 100, 19);
    }

    // ------------------------------------------------------------ static art
    void paintBackground(Graphics& g, const Live& live) override {
        const auto& F = Fonts::get();
        const float W = 760, H = 849;
        g.fillAll(windowColour());

        // walnut cheeks
        for (float x0 : {1.0f, W - 21.0f}) {
            Rectangle<float> c(x0, 1, 20, H - 2);
            ColourGradient wood(Colour(0xff2b170d), c.getX(), 0, Colour(0xff2a160b), c.getRight(), 0, false);
            wood.addColour(0.35, Colour(0xff5b331c));
            wood.addColour(0.62, Colour(0xff4a2915));
            g.setGradientFill(wood);
            g.fillRect(c);
            // grain: long wavy fibres of varying darkness
            juce::Random r((juce::int64)x0 + 7);
            for (int f = 0; f < 15; ++f) {
                const float baseX = c.getX() + 1.0f + r.nextFloat() * 18.0f;
                const float amp = 0.6f + r.nextFloat() * 1.6f, per = 90.0f + r.nextFloat() * 160.0f, ph = r.nextFloat() * 6.28f;
                const bool dark = r.nextFloat() < 0.65f;
                const float a = dark ? 0.12f + r.nextFloat() * 0.22f : 0.04f + r.nextFloat() * 0.06f;
                juce::Path p;
                p.startNewSubPath(baseX, c.getY());
                for (float y = c.getY(); y <= c.getBottom(); y += 6.0f)
                    p.lineTo(juce::jlimit(c.getX(), c.getRight() - 1, baseX + amp * std::sin(y / per * 6.28f + ph)), y);
                g.setColour(dark ? Colour(0xff140802).withAlpha(a) : Colour(0xffffc08a).withAlpha(a));
                g.strokePath(p, juce::PathStrokeType(dark ? 0.8f + r.nextFloat() * 0.9f : 0.7f));
            }
            g.setTiledImageFill(noiseTexture(), 0, 0, 1.0f);
            g.fillRect(c);
            g.setColour(Colours::white.withAlpha(0.06f));
            g.fillRect(x0 < 10 ? c.getX() : c.getRight() - 1, c.getY(), 1.0f, c.getHeight());
            g.setColour(Colours::black.withAlpha(0.5f));
            g.fillRect(x0 < 10 ? c.getRight() - 2 : c.getX(), c.getY(), 2.0f, c.getHeight());
        }

        fillNoise(g, {21, 31, W - 42, H - 32}, col::paintDk);

        // title plate
        {
            Rectangle<float> pl(21, 1, W - 42, 30);
            brushedBar(g, pl, col::alu1, col::alu2);
            g.setColour(Colours::white.withAlpha(0.55f));
            g.fillRect(pl.getX(), pl.getY(), pl.getWidth(), 1.0f);
            g.setColour(Colour(0xff07080a));
            g.fillRect(pl.getX(), pl.getBottom() - 1, pl.getWidth(), 1.0f);
            screw(g, {32.5f, 15.5f}, 35.0f);
            screw(g, {727.5f, 15.5f}, -20.0f);
            text(g, "PULSENS", F.labelBold(14.0f, 0.18f), col::aluInk, {45, 5, 80, 20}, Justification::centredLeft,
                 Colours::white.withAlpha(0.55f));
            text(g, kr("NS-1 · 노이즈 억제"), F.krSemiF(11.5f, 0.1f), Colour(0xff4a5056), {118, 5, 200, 20},
                 Justification::centredLeft);
            text(g, live.rateText().toUpperCase() + kr(" · 32-BIT FLOAT"), F.label(10.5f, 0.14f), Colour(0xff4a5056),
                 {340, 5, 266, 20}, Justification::centredRight);
        }

        const char* titles[4] = {"NOISE & CLICK", "BREATH & MIX", "BAND GAINS", "METERS"};
        const char* rights[4] = {"PULSE · NS-1", "LATENCY", "100 Hz — 17.8 kHz", "PEAK · 1.1 s"};
        for (int i = 0; i < 4; ++i) {
            const auto s = kSect[i];
            g.setColour(Colour(0xff0b0d10));
            g.fillRoundedRectangle(s, 2.0f);
            fillNoise(g, s.reduced(1), col::paint);
            g.setColour(Colours::white.withAlpha(0.09f));
            g.fillRect(s.getX() + 1, s.getY() + 25, s.getWidth() - 2, 1.0f);
            g.setColour(Colours::black.withAlpha(0.4f));
            g.fillRect(s.getX() + 1, s.getBottom() - 2, s.getWidth() - 2, 1.0f);
            Rectangle<float> bar(s.getX() + 1, s.getY() + 1, s.getWidth() - 2, 24);
            brushedBar(g, bar, Colour(0xffa8adb1), Colour(0xff878d91));
            g.setColour(Colour(0xff07080a));
            g.fillRect(bar.getX(), bar.getBottom() - 1, bar.getWidth(), 1.0f);
            text(g, titles[i], F.labelBold(11.5f, 0.16f), Colour(0xff20262b), bar.withTrimmedLeft(10),
                 Justification::centredLeft, Colours::white.withAlpha(0.45f));
            text(g, kr(rights[i]), F.monoF(10.0f, 0.04f), Colour(0xff3c434a), bar.withTrimmedRight(10),
                 Justification::centredRight);
        }

        const char* capTop[3] = {"NOISE REDUCTION", "CLICK REDUCTION", "CLICK THRESHOLD"};
        const char* hintTop[3] = {"잡음 억제량", "클릭·튀는 소리", "감지 문턱"};
        const float colX[3] = {48, 271, 495};
        for (int i = 0; i < 3; ++i) {
            text(g, capTop[i], F.label(12.5f, 0.1f), col::inkDim, {colX[i], 165, 217, 16}, Justification::centred);
            text(g, kr(hintTop[i]), F.krF(10.0f, 0.02f), col::hint, {colX[i], 218, 217, 14}, Justification::centred);
        }
        text(g, "BREATH CONTROL", F.label(12.0f, 0.1f), col::inkDim, {48, 335, 162, 14}, Justification::centred);
        text(g, kr("숨소리 제어"), F.krF(10.0f, 0.02f), col::inkMute, {48, 356, 162, 14}, Justification::centred);
        text(g, "BREATH LEVEL", F.label(12.0f, 0.1f), col::inkDim, {216, 365, 154, 14}, Justification::centred);
        text(g, "MIX", F.label(12.0f, 0.1f), col::inkDim, {375, 365, 154, 14}, Justification::centred);
        text(g, "LATENCY MODE", F.label(12.0f, 0.1f), col::inkDim, {535, 327, 177, 14}, Justification::centred);
        text(g, kr("지연 모드"), F.krF(10.0f, 0.02f), col::inkMute, {535, 348, 177, 14}, Justification::centred);

        // knob scales (ticks just outside the knob rim)
        for (int i = 0; i < kNumCtl; ++i) {
            const auto b = kKnob[i].toFloat();
            const auto c = b.getCentre();
            const float R = b.getWidth() * 0.5f;
            g.setColour(col::ink.withAlpha(0.38f));
            for (int t = 0; t <= 9; ++t) {
                const float a = juce::degreesToRadians(-135.0f + (float)t * 30.0f);
                const float r0 = R + 2.0f, r1 = R + (t == 0 || t == 9 ? 7.0f : 5.5f);
                g.drawLine(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a), 1.0f);
            }
        }

        // spectrum well + axis
        {
            const auto w = kSpectrum;
            g.setGradientFill(ColourGradient(Colour(0xff232d33), 0, w.getY(), Colour(0xff182026), 0, w.getBottom(), false));
            g.fillRoundedRectangle(w, 2.0f);
            for (int i = 0; i < 6; ++i) {
                g.setColour(Colours::black.withAlpha(0.6f * (1.0f - (float)i / 6.0f)));
                g.fillRect(w.getX(), w.getY() + (float)i, w.getWidth(), 1.0f);
            }
            g.setColour(Colours::white.withAlpha(0.07f));
            g.fillRect(w.getX(), w.getBottom(), w.getWidth(), 1.0f);
            // unlit LED segments are static: draw them once here
            for (int b = 0; b < kBands; ++b)
                for (int j = 0; j < kLedRows; ++j) {
                    g.setColour(ledAmber(j) ? col::ledAOff : col::ledGOff);
                    g.fillRect(ledSeg(b, j));
                }
            const char* ax[6] = {"100", "500", "1k", "4k", "8k", "17.8k"};
            const auto f = F.monoF(9.0f);
            const float x0 = 58, x1 = 702;
            for (int i = 0; i < 6; ++i) {
                const float tw = textWidth(f, ax[i]);
                const float x = i == 0 ? x0 : i == 5 ? x1 - tw : x0 + (x1 - x0) * (float)i / 5.0f - tw * 0.5f;
                text(g, ax[i], f, col::inkMute, {x, 550, tw + 2, 11}, Justification::centredLeft);
            }
        }

        const char* names[7] = {"Input", "Output", "Noise reduction", "Click", "Breath", "Transient pass", "Voice (VAD)"};
        for (int i = 0; i < 7; ++i) {
            const float y = kMeterY0 + kMeterDy * (float)i;
            text(g, names[i], F.krF(12.0f), col::inkDim, {48, y, 150, 18}, Justification::centredLeft);
            Rectangle<float> tr(208, y + 4, 416, 9);
            g.setColour(Colour(0xff0a0d0f));
            g.fillRoundedRectangle(tr, 1.0f);
            g.setColour(Colours::black.withAlpha(0.6f));
            g.fillRect(tr.getX(), tr.getY(), tr.getWidth(), 2.0f);
            g.setColour(Colours::white.withAlpha(0.06f));
            g.fillRect(tr.getX(), tr.getBottom(), tr.getWidth(), 1.0f);
        }

        text(g, kr("PULSE NS-1 · v" JucePlugin_VersionString " · LATENCY ") + live.latencyText(), F.monoF(10.0f, 0.04f),
             col::inkMute, {41, 806, 400, 20}, Justification::centredLeft);
    }

    // ------------------------------------------------------------ meters
    void paintLive(Graphics& g, const Live& L) override {
        const auto& F = Fonts::get();
        // lit LED segments only (unlit ones are part of the cached background)
        for (int b = 0; b < kBands; ++b) {
            const float db = 20.0f * std::log10(juce::jmax(L.bands[b], 1e-4f));
            const int lit = juce::jlimit(0, kLedRows, juce::roundToInt((db + 48.0f) / 48.0f * kLedRows));
            if (lit == 0) continue;
            // one soft halo per column
            const auto top = ledSeg(b, lit - 1), bot = ledSeg(b, 0);
            g.setColour(col::ledG.withAlpha(0.12f));
            g.fillRect(Rectangle<float>(top.getX() - 1.5f, top.getY() - 1.5f, kLedW + 3.0f, bot.getBottom() - top.getY() + 3.0f));
            for (int j = 0; j < lit; ++j) {
                g.setColour(ledAmber(j) ? col::ledA : col::ledG);
                g.fillRect(ledSeg(b, j));
            }
        }

        struct M { float frac; juce::String val; bool green; };
        auto lvl = [](float db) { return (db + 60.0f) / 60.0f; };
        const M ms[7] = {
            {lvl(L.inDb), fmt(juce::jmax(L.inDb, -99.9f), 1) + " dB", false},
            {lvl(L.outDb), fmt(juce::jmax(L.outDb, -99.9f), 1) + " dB", false},
            {L.nr / L.nrMax, fmt(L.nr, 1) + " dB", true},
            {-L.click / 24.0f, fmt(L.click, 1) + " dB", false},
            {-L.breath / 24.0f, fmt(L.breath, 1) + " dB", false},
            {L.open, juce::String(juce::roundToInt(L.open * 100)) + " %", false},
            {L.vad, juce::String(juce::roundToInt(L.vad * 100)) + " %", false},
        };
        for (int i = 0; i < 7; ++i) {
            const float y = kMeterY0 + kMeterDy * (float)i;
            const Rectangle<float> tr(208, y + 4, 416, 9);
            const float w = tr.getWidth() * juce::jlimit(0.02f, 1.0f, ms[i].frac);
            const Colour c = ms[i].green ? col::ledG : col::ledA;
            g.saveState();
            g.reduceClipRegion(tr.withWidth(w).toNearestInt());
            g.setColour(c.withAlpha(0.18f));
            g.fillRect(tr.withWidth(w));
            g.setColour(c);
            for (float x = tr.getX(); x < tr.getX() + w; x += 8.0f) g.fillRect(x, tr.getY(), 6.0f, tr.getHeight());
            g.restoreState();
            g.setColour(c.withAlpha(0.12f));
            g.fillRect(tr.withWidth(w).expanded(0, 2));
            glowText(g, ms[i].val, F.monoF(10.5f), col::amber, {634, y + 1, 78, 16}, Justification::centredRight, 0.4f);
        }
    }

    // ------------------------------------------------------------ knob
    void drawKnob(Graphics& g, Knob& s) override {
        const float pos = (float)s.valueToProportionOfLength(s.getValue());
        const auto b = s.getLocalBounds().toFloat().reduced((float)kKnobPad);
        const float d = b.getWidth();
        const auto c = b.getCentre();
        const float R = d * 0.5f;
        const bool big = d > 70.0f;

        juce::Path disc;
        disc.addEllipse(b);
        juce::DropShadow(Colours::black.withAlpha(0.6f), 8, {0, 4}).drawForPath(g, disc);
        {
            ColourGradient grad(Colour(0xff6a7075), b.getX() + d * 0.38f, b.getY() + d * 0.30f, Colour(0xff191b1d),
                                b.getX() + d * 0.38f + d * 0.93f, b.getY() + d * 0.30f, true);
            grad.addColour(0.42, Colour(0xff4a4f54));
            grad.addColour(0.72, Colour(0xff2b2e32));
            g.setGradientFill(grad);
            g.fillEllipse(b);
            ColourGradient hl(Colours::white.withAlpha(0.18f), c.x, b.getY() + d * 0.4f, Colours::transparentWhite,
                              c.x + d * 0.6f, b.getY() + d * 0.4f, true);
            g.setGradientFill(hl);
            g.fillEllipse(b);
        }
        {
            juce::Path ribs;
            for (int i = 0; i < 60; ++i) {
                const float a0 = juce::degreesToRadians((float)i * 6.0f), a1 = juce::degreesToRadians((float)i * 6.0f + 2.0f);
                ribs.addPieSegment(b, a0, a1, 0.64f);
            }
            g.setColour(Colours::black.withAlpha(0.45f));
            g.fillPath(ribs);
        }
        g.setColour(Colours::white.withAlpha(0.35f));
        arc(g, b.reduced(0.5f), -0.9f, 0.9f, 1.0f);
        g.setColour(Colour(0xff0b0d0f));
        g.drawEllipse(b.expanded(0.5f), 1.0f);

        const auto cap = b.reduced(11.0f);
        {
            ColourGradient grad(Colour(0xff8e9499), cap.getX() + cap.getWidth() * 0.40f, cap.getY() + cap.getHeight() * 0.32f,
                                Colour(0xff23262a), cap.getRight(), cap.getBottom(), true);
            grad.addColour(0.55, Colour(0xff565c62));
            g.setGradientFill(grad);
            g.fillEllipse(cap);
            g.setColour(Colours::white.withAlpha(0.4f));
            arc(g, cap.reduced(0.5f), -0.8f, 0.8f, 1.0f);
            g.setColour(Colours::black.withAlpha(0.45f));
            arc(g, cap.reduced(1.0f), 2.4f, 3.9f, 2.0f);
        }

        const float ang = juce::degreesToRadians(-135.0f + pos * 270.0f);
        const float nTop = R - 5.0f, nBot = big ? R - 31.0f : R - 25.0f;
        juce::Path needle;
        needle.addRoundedRectangle(-1.5f, -nTop, 3.0f, nTop - nBot, 1.5f);
        needle.applyTransform(juce::AffineTransform::rotation(ang).translated(c));
        glow(g, needle, Colour(0x73fff5dc), 6);
        g.setGradientFill(ColourGradient(Colour(0xfffffdf4), c.x, c.y - nTop, col::ivory, c.x, c.y - nBot, false));
        g.fillPath(needle);

        if (s.hasKeyboardFocus(true)) {
            g.setColour(col::amber.withAlpha(0.35f));
            g.drawEllipse(b.expanded(2.0f), 1.0f);
        }
    }

    // ------------------------------------------------------------ readout
    void drawReadout(Graphics& g, Readout& r, bool hover) override {
        auto b = r.getLocalBounds().toFloat();
        g.setColour(Colour(0xff030202));
        g.fillRoundedRectangle(b, 2.0f);
        g.setColour(Colour(0xff0b0705));
        g.fillRoundedRectangle(b.reduced(1.0f), 1.5f);
        for (int i = 0; i < 4; ++i) {
            g.setColour(Colours::black.withAlpha(0.6f * (1.0f - (float)i / 4.0f)));
            g.fillRect(b.getX() + 1, b.getY() + 1 + (float)i, b.getWidth() - 2, 1.0f);
        }
        g.setColour(Colours::white.withAlpha(0.07f));
        g.fillRect(b.getX(), b.getBottom() - 0.5f, b.getWidth(), 1.0f);
        if (hover) {
            g.setColour(col::amber.withAlpha(0.25f));
            g.drawRoundedRectangle(b.reduced(0.5f), 2.0f, 1.0f);
        }
        if (r.editing()) return;
        const auto& F = Fonts::get();
        valueWithUnit(g, r.valueText(true), F.monoF(12.0f), col::amber, r.unit(), F.monoF(9.0f, 0.05f), col::amberUnit, b,
                      Justification::centred, 4.0f, b.getCentreY() + 4.0f, 0.55f);
    }

    void styleEditor(juce::TextEditor& ed, Readout&) override {
        ed.setFont(Fonts::get().monoF(12.0f));
        ed.setJustification(Justification::centred);
        ed.setColour(juce::TextEditor::backgroundColourId, Colour(0xff0b0705));
        ed.setColour(juce::TextEditor::textColourId, col::amber);
        ed.setColour(juce::TextEditor::highlightColourId, col::amber.withAlpha(0.35f));
        ed.setColour(juce::TextEditor::highlightedTextColourId, Colours::white);
        ed.setColour(juce::CaretComponent::caretColourId, col::amber);
        ed.setColour(juce::TextEditor::outlineColourId, col::amber.withAlpha(0.6f));
        ed.setColour(juce::TextEditor::focusedOutlineColourId, col::amber);
        ed.setIndents(2, 4);
    }

    // ------------------------------------------------------------ keys
    void drawKey(Graphics& g, Key& k, bool on, bool over, bool down) override {
        if (k.kind == Key::Breath) lampKey(g, k, on, over, down);
        else bigKey(g, k, on, over, down);
    }

    static void lampKey(Graphics& g, Key& k, bool on, bool over, bool down) {
        auto r = k.getLocalBounds().toFloat().reduced(0.0f, 1.0f).withTrimmedBottom(2.0f);
        if (down) r = r.translated(0, 1);
        if (on) {
            juce::Path p;
            p.addRoundedRectangle(r, 2.0f);
            glow(g, p, Colour(0x736fda75), 14);
            g.setColour(Colour(0xff08200e));
            g.fillRoundedRectangle(r.translated(0, 2), 2.0f);
            g.setGradientFill(ColourGradient(Colour(0xff8eeb92), r.getCentreX(), r.getY() + r.getHeight() * 0.3f,
                                             Colour(0xff479c4d), r.getRight(), r.getBottom(), true));
            g.fillRoundedRectangle(r, 2.0f);
        } else {
            g.setColour(Colour(0xff0d0e10));
            g.fillRoundedRectangle(r.translated(0, 2), 2.0f);
            g.setGradientFill(ColourGradient(Colour(0xff3d4146), 0, r.getY(), Colour(0xff27292d), 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 2.0f);
            g.setColour(Colours::white.withAlpha(0.14f));
            g.fillRect(r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
        }
        if (over) {
            g.setColour(Colours::white.withAlpha(0.05f));
            g.fillRoundedRectangle(r, 2.0f);
        }
        const auto f = Fonts::get().labelBold(12.0f, 0.08f);
        const float tw = textWidth(f, k.getButtonText());
        const float x0 = r.getCentreX() - (tw + 15.0f) * 0.5f;
        Rectangle<float> lamp(x0, r.getCentreY() - 4.0f, 8.0f, 8.0f);
        if (on) {
            juce::Path lp;
            lp.addEllipse(lamp);
            glow(g, lp, Colour(0xff6fda75), 8);
            ColourGradient lg(Colour(0xffe5ffe6), lamp.getX() + 3.2f, lamp.getY() + 2.8f, Colour(0xff1d5a26),
                              lamp.getRight(), lamp.getBottom(), true);
            lg.addColour(0.55, Colour(0xff6fda75));
            g.setGradientFill(lg);
        } else {
            g.setGradientFill(ColourGradient(Colour(0xff59524a), lamp.getX() + 3.2f, lamp.getY() + 2.8f,
                                             Colour(0xff231f1b), lamp.getRight(), lamp.getBottom(), true));
        }
        g.fillEllipse(lamp);
        text(g, k.getButtonText(), f, on ? Colour(0xff0f2414) : Colour(0xff9aa0a6),
             {x0 + 15.0f, r.getY(), tw + 4.0f, r.getHeight()}, Justification::centredLeft);
    }

    static void bigKey(Graphics& g, Key& k, bool on, bool over, bool down) {
        auto r = k.getLocalBounds().toFloat().withTrimmedBottom(3.0f);
        const float press = down ? 2.0f : 0.0f;
        if (on) {
            juce::Path p;
            p.addRoundedRectangle(r, 3.0f);
            glow(g, p, Colour(0x4cf8ac3d), 16);
            g.setColour(Colour(0xff3b2606));
            g.fillRoundedRectangle(r.translated(0, 3), 3.0f);
            r = r.translated(0, press);
            g.setGradientFill(ColourGradient(Colour(0xffffd474), r.getCentreX(), r.getY() + r.getHeight() * 0.25f,
                                             Colour(0xffe1901f), r.getRight(), r.getBottom(), true));
        } else {
            g.setColour(Colour(0xff4c5358));
            g.fillRoundedRectangle(r.translated(0, 3), 3.0f);
            r = r.translated(0, press);
            g.setGradientFill(ColourGradient(Colour(0xffd3d6d8), 0, r.getY(), Colour(0xff9fa5a9), 0, r.getBottom(), false));
        }
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(Colours::white.withAlpha(on ? 0.5f : 0.6f));
        g.fillRect(r.getX() + 3, r.getY(), r.getWidth() - 6, 1.0f);
        if (over) {
            g.setColour(Colours::white.withAlpha(0.08f));
            g.fillRoundedRectangle(r, 3.0f);
        }
        text(g, "BYPASS", Fonts::get().labelBold(12.5f, 0.1f), on ? Colour(0xff2a1a05) : Colour(0xff232a30), r,
             Justification::centred);
    }

    // ------------------------------------------------------------ latency slide switch
    void drawSelector(Graphics& g, Selector& s) override {
        auto r = s.getLocalBounds().toFloat();
        g.setColour(Colours::white.withAlpha(0.5f));
        g.fillRoundedRectangle(r.translated(0, 1), 3.0f);
        g.setGradientFill(ColourGradient(Colour(0xff1a1d21), 0, r.getY(), Colour(0xff2b3036), 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, 3.0f);
        for (int i = 0; i < 3; ++i) {
            g.setColour(Colours::black.withAlpha(0.5f * (1.0f - (float)i / 3.0f)));
            g.fillRect(r.getX() + 2, r.getY() + (float)i, r.getWidth() - 4, 1.0f);
        }
        const float half = r.getWidth() * 0.5f;
        Rectangle<float> th(r.getX() + 2.0f + s.thumb() * half, r.getY() + 2.0f, half - 4.0f, r.getHeight() - 4.0f);
        g.setColour(Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(th.translated(0, 1), 2.0f);
        g.setGradientFill(ColourGradient(Colour(0xfff2efe6), 0, th.getY(), Colour(0xffbdb8ab), 0, th.getBottom(), false));
        g.fillRoundedRectangle(th, 2.0f);
        g.setColour(Colours::black.withAlpha(0.12f));
        for (float x = th.getX(); x < th.getRight(); x += 3.0f) g.fillRect(x, th.getY(), 1.0f, th.getHeight());
        g.setColour(Colours::white);
        g.fillRect(th.getX() + 1, th.getY(), th.getWidth() - 2, 1.0f);
        const auto f = Fonts::get().labelBold(11.0f, 0.04f);
        const char* labels[2] = {"Zero (0 ms)", "Low (5 ms)"};
        for (int i = 0; i < 2; ++i)
            text(g, labels[i], f, i == s.index() ? Colour(0xff121417) : Colour(0xff8c939b),
                 {r.getX() + (float)i * half, r.getY(), half, r.getHeight()}, Justification::centred);
    }

    // ------------------------------------------------------------ theme picker: 4 small plate keys
    void drawPicker(Graphics& g, ThemePicker& p) override {
        const float w = (float)p.getWidth() / 4.0f;
        const auto f = Fonts::get().labelBold(11.0f, 0.05f);
        for (int i = 0; i < 4; ++i) {
            const Rectangle<float> r((float)i * w + 1.5f, 0.5f, w - 3.0f, (float)p.getHeight() - 1.5f);
            const bool on = i == p.current;
            g.setColour(Colours::black.withAlpha(0.45f));
            g.fillRoundedRectangle(r.translated(0, 1), 2.0f);
            if (on) {
                g.setGradientFill(ColourGradient(Colour(0xff1a1611), 0, r.getY(), Colour(0xff2a221a), 0, r.getBottom(), false));
                g.fillRoundedRectangle(r, 2.0f);
                glowText(g, juce::String::charToString((juce::juce_wchar)('A' + i)), f, col::amber, r,
                         Justification::centred, 0.6f, 1.2f);
            } else {
                g.setGradientFill(ColourGradient(i == p.hover ? Colour(0xffe2e5e7) : Colour(0xffcfd3d6), 0, r.getY(),
                                                 Colour(0xff9ca2a6), 0, r.getBottom(), false));
                g.fillRoundedRectangle(r, 2.0f);
                g.setColour(Colours::white.withAlpha(0.6f));
                g.fillRect(r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
                text(g, juce::String::charToString((juce::juce_wchar)('A' + i)), f, Colour(0xff2a3036), r,
                     Justification::centred);
            }
        }
    }
};

} // namespace

std::unique_ptr<Theme> makeVintage() { return std::make_unique<Vintage>(); }

} // namespace ui
