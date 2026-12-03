#include "PluginEditor.h"

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Rectangle;
using juce::Justification;
using namespace ui;

namespace {

juce::String kr(const char* s) { return juce::String::fromUTF8(s); }

// Element geometry measured from the HTML mock-up (px, relative to the window).
const Rectangle<float> kSect[4] = {{37, 45, 686, 201}, {37, 258, 686, 166}, {37, 436, 686, 142}, {37, 590, 686, 198}};
const Rectangle<int> kKnob[3] = {{119, 82, 76, 76}, {342, 82, 76, 76}, {565, 82, 76, 76}};
const Rectangle<int> kKnobSmall[2] = {{261, 295, 62, 62}, {421, 295, 62, 62}};
const Rectangle<int> kReadTop[3] = {{109, 188, 96, 24}, {332, 188, 96, 24}, {555, 188, 96, 24}};
const Rectangle<int> kReadBot[2] = {{244, 387, 96, 24}, {404, 387, 96, 24}};
const Rectangle<float> kSpectrum{48, 461, 664, 104};
constexpr float kMeterY0 = 621, kMeterDy = 23;

} // namespace

PulseNS1Editor::PulseNS1Editor(PulseNS1Processor& p)
    : AudioProcessorEditor(&p), proc_(p),
      kReduction_(p.state(), ParamID::reduction), kClickRed_(p.state(), ParamID::clickReduction),
      kClickThr_(p.state(), ParamID::clickThreshold), kBreathLvl_(p.state(), ParamID::breathLevel),
      kMix_(p.state(), ParamID::mix),
      rReduction_(kReduction_, "dB", 1, true), rClickRed_(kClickRed_, "dB", 1, true),
      rClickThr_(kClickThr_, "dBFS", 1, true), rBreathLvl_(kBreathLvl_, "dB", 1, true, -1.0f),
      rMix_(kMix_, "%", 0, false),
      breathKey_(p.state(), ParamID::breathControl, "BREATH"),
      latency_(p.state(), ParamID::latencyMode, {"Zero (0 ms)", "Low (5 ms)"}),
      bypass_(p.state(), ParamID::bypass, "BYPASS") {
    setLookAndFeel(&lnf_);
    addAndMakeVisible(panel_);
    panel_.setBounds(0, 0, kW, kH);
    panel_.addAndMakeVisible(bg_);
    panel_.addAndMakeVisible(live_);
    bg_.setBounds(0, 0, kW, kH);
    live_.setBounds(0, 0, kW, kH);

    Knob* top[3] = {&kReduction_, &kClickRed_, &kClickThr_};
    Readout* topR[3] = {&rReduction_, &rClickRed_, &rClickThr_};
    for (int i = 0; i < 3; ++i) {
        panel_.addAndMakeVisible(*top[i]);
        top[i]->setBounds(kKnob[i].expanded(4));
        panel_.addAndMakeVisible(*topR[i]);
        topR[i]->setBounds(kReadTop[i]);
    }
    Knob* bot[2] = {&kBreathLvl_, &kMix_};
    Readout* botR[2] = {&rBreathLvl_, &rMix_};
    for (int i = 0; i < 2; ++i) {
        panel_.addAndMakeVisible(*bot[i]);
        bot[i]->setBounds(kKnobSmall[i].expanded(4));
        panel_.addAndMakeVisible(*botR[i]);
        botR[i]->setBounds(kReadBot[i]);
    }
    kReduction_.setTooltip(kr("잡음 억제량 — 드래그 / 휠 / 더블클릭 = 기본값"));
    kClickRed_.setTooltip(kr("클릭 감쇠량"));
    kClickThr_.setTooltip(kr("이보다 작은 순간음은 클릭, 크면 박수로 보고 통과"));
    kBreathLvl_.setTooltip(kr("호흡을 말소리보다 최소 몇 dB 아래로 둘지"));
    kMix_.setTooltip(kr("원음/처리음 비율 (100% 권장)"));

    panel_.addAndMakeVisible(breathKey_);
    breathKey_.setBounds(81, 295, 96, 33);
    panel_.addAndMakeVisible(latency_);
    latency_.setBounds(550, 295, 148, 22);
    panel_.addAndMakeVisible(bypass_);
    bypass_.setBounds(635, 802, 84, 33);

    setResizable(true, true);
    setResizeLimits(kW * 7 / 10, kH * 7 / 10, kW * 3 / 2, kH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double)kW / kH);
    setSize(kW, kH);
    startTimerHz(30);
}

PulseNS1Editor::~PulseNS1Editor() { setLookAndFeel(nullptr); }

void PulseNS1Editor::resized() {
    const float s = (float)getWidth() / (float)kW;
    panel_.setTransform(juce::AffineTransform::scale(s));
}

ui::Readout* PulseNS1Editor::readoutFor(const juce::String& id) {
    if (id == ParamID::reduction) return &rReduction_;
    if (id == ParamID::clickReduction) return &rClickRed_;
    if (id == ParamID::clickThreshold) return &rClickThr_;
    if (id == ParamID::breathLevel) return &rBreathLvl_;
    if (id == ParamID::mix) return &rMix_;
    return nullptr;
}

void PulseNS1Editor::timerCallback() {
    const auto& m = proc_.meters();
    auto smooth = [](float& v, float t, float k = 0.4f) { v += k * (t - v); };
    for (int b = 0; b < vk::kNumBands; ++b) smooth(bands_[b], m.bandGain[b].load(), 0.5f);
    in_ = m.inputDb.load();
    out_ = m.outputDb.load();
    // "PEAK · 1.1 s": hold the peak for 1.1 s, then fall
    auto hold = [](float v, float& h, int& t) {
        if (v >= h) { h = v; t = 33; }
        else if (t > 0) --t;
        else h = juce::jmax(v, h - 1.5f);
    };
    hold(in_, inHold_, inHoldT_);
    hold(out_, outHold_, outHoldT_);
    smooth(nr_, m.noiseReductionDb.load());
    smooth(click_, m.clickGainDb.load());
    smooth(breath_, m.breathGainDb.load());
    smooth(open_, m.transientOpen.load());
    smooth(vad_, m.vad.load());
    live_.repaint(kSpectrum.toNearestInt().expanded(2));
    live_.repaint(Rectangle<int>(40, 615, 680, 170));

    if (proc_.getSampleRate() != shownRate_ || proc_.getLatencySamples() != shownLatency_) {
        shownRate_ = proc_.getSampleRate();
        shownLatency_ = proc_.getLatencySamples();
        bg_.repaint();
    }
}

// ---------------------------------------------------------------- static artwork

void PulseNS1Editor::Background::paint(juce::Graphics& g) {
    const auto& F = Fonts::get();
    const float W = (float)kW, H = (float)kH;

    g.fillAll(Colour(0xff05070a));
    // walnut cheeks
    for (float x0 : {1.0f, W - 21.0f}) {
        Rectangle<float> c(x0, 1, 20, H - 2);
        ColourGradient wood(Colour(0xff2b170d), c.getX(), 0, Colour(0xff2a160b), c.getRight(), 0, false);
        wood.addColour(0.35, Colour(0xff5b331c));
        wood.addColour(0.62, Colour(0xff4a2915));
        g.setGradientFill(wood);
        g.fillRect(c);
        juce::Random r((juce::int64)x0);
        for (float y = c.getY(); y < c.getBottom(); y += 1.0f) {
            // grain: slightly slanted fibres
            for (float off : {0.0f, 9.0f}) {
                const float x = c.getX() + std::fmod(off + y * 0.017f, 15.0f);
                g.setColour(Colours::black.withAlpha(off == 0.0f ? 0.22f : 0.12f));
                g.fillRect(x, y, 1.0f, 1.0f);
            }
            g.setColour(Colour(0x0dffbe8c));
            g.fillRect(c.getX() + std::fmod(4.0f + y * 0.017f, 15.0f), y, 1.0f, 1.0f);
        }
        g.setTiledImageFill(noiseTexture(), 0, 0, 1.0f);
        g.fillRect(c);
        g.setColour(Colours::black.withAlpha(0.5f));
        g.fillRect(x0 < 10 ? c.getRight() - 2 : c.getX(), c.getY(), 2.0f, c.getHeight());
    }

    // console body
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
        const double sr = ed.proc_.getSampleRate();
        const juce::String rate = sr > 0 ? juce::String(sr / 1000.0, (std::fmod(sr, 1000.0) == 0.0) ? 0 : 1) + " KHZ"
                                         : juce::String("-- KHZ");
        text(g, rate + kr(" · 32-BIT FLOAT"), F.label(10.5f, 0.14f), Colour(0xff4a5056), {460, 5, 250, 20},
             Justification::centredRight);
    }

    // sections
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

    // knob captions + hints (section 1)
    const char* capTop[3] = {"NOISE REDUCTION", "CLICK REDUCTION", "CLICK THRESHOLD"};
    const char* hintTop[3] = {"잡음 억제량", "클릭·튀는 소리", "감지 문턱"};
    const float colX[3] = {48, 271, 495};
    for (int i = 0; i < 3; ++i) {
        Rectangle<float> cell(colX[i], 82, 217, 149);
        text(g, capTop[i], F.label(12.5f, 0.1f), col::inkDim, {cell.getX(), 165, cell.getWidth(), 16}, Justification::centred);
        text(g, kr(hintTop[i]), F.krF(10.0f, 0.02f), col::hint, {cell.getX(), 218, cell.getWidth(), 14}, Justification::centred);
    }
    // section 2
    text(g, "BREATH CONTROL", F.label(12.0f, 0.1f), col::inkDim, {48, 335, 162, 14}, Justification::centred);
    text(g, kr("숨소리 제어"), F.krF(10.0f, 0.02f), col::inkMute, {48, 356, 162, 14}, Justification::centred);
    text(g, "BREATH LEVEL", F.label(12.0f, 0.1f), col::inkDim, {216, 365, 154, 14}, Justification::centred);
    text(g, "MIX", F.label(12.0f, 0.1f), col::inkDim, {375, 365, 154, 14}, Justification::centred);
    text(g, "LATENCY MODE", F.label(12.0f, 0.1f), col::inkDim, {535, 327, 177, 14}, Justification::centred);
    text(g, kr("지연 모드"), F.krF(10.0f, 0.02f), col::inkMute, {535, 348, 177, 14}, Justification::centred);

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
        const char* ax[6] = {"100", "500", "1k", "4k", "8k", "17.8k"};
        const auto f = F.monoF(9.0f);
        const float x0 = 58, x1 = 702;
        for (int i = 0; i < 6; ++i) {
            const float tw = juce::GlyphArrangement::getStringWidth(f, ax[i]);
            const float x = i == 0 ? x0 : i == 5 ? x1 - tw : x0 + (x1 - x0) * (float)i / 5.0f - tw * 0.5f;
            text(g, ax[i], f, col::inkMute, {x, 550, tw + 2, 11}, Justification::centredLeft);
        }
    }

    // meter names + empty tracks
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

    // footer
    const int lat = ed.proc_.getLatencySamples();
    const double sr = ed.proc_.getSampleRate();
    const juce::String latTxt = sr > 0 ? juce::String(1000.0 * lat / sr, 1) + " ms" : juce::String("0 ms");
    text(g, kr("PULSE NS-1 · v" JucePlugin_VersionString " · LATENCY ") + latTxt, F.monoF(10.0f, 0.04f), col::inkMute,
         {41, 806, 400, 20}, Justification::centredLeft);
}

// ---------------------------------------------------------------- live meters

void PulseNS1Editor::Live::paint(juce::Graphics& g) {
    const auto& F = Fonts::get();

    // band gains: 32 bars x 16 LED rows, dB scale -48..0
    constexpr int rows = 16;
    const float x0 = 58, x1 = 702, gap = 3.0f;
    const float bw = (x1 - x0 - gap * (vk::kNumBands - 1)) / vk::kNumBands;
    const float bottom = 547;
    for (int b = 0; b < vk::kNumBands; ++b) {
        const float db = 20.0f * std::log10(juce::jmax(ed.bands_[b], 1e-4f));
        const int lit = juce::jlimit(0, rows, juce::roundToInt((db + 48.0f) / 48.0f * rows));
        const float x = x0 + (float)b * (bw + gap);
        for (int j = 0; j < rows; ++j) {
            const bool amberRow = (float)j > rows * 0.72f;
            const bool on = j < lit;
            const Rectangle<float> seg(x, bottom - (float)(j + 1) * 4.0f + 1.0f, bw, 3.0f);
            if (on) {
                g.setColour((amberRow ? col::ledA : col::ledG).withAlpha(0.25f));
                g.fillRoundedRectangle(seg.expanded(1.5f), 1.5f);
            }
            g.setColour(on ? (amberRow ? col::ledA : col::ledG) : (amberRow ? col::ledAOff : col::ledGOff));
            g.fillRoundedRectangle(seg, 0.5f);
        }
    }

    // meter strips
    const float nrMax = juce::jmax(1.0f, ed.proc_.state().getRawParameterValue(ParamID::reduction)->load());
    struct M { float frac; juce::String val; bool green; };
    auto lvl = [](float db) { return (db + 60.0f) / 60.0f; };
    const M ms[7] = {
        {lvl(ed.inHold_), juce::String(juce::jmax(ed.inHold_, -99.9f), 1) + " dB", false},
        {lvl(ed.outHold_), juce::String(juce::jmax(ed.outHold_, -99.9f), 1) + " dB", false},
        {ed.nr_ / nrMax, juce::String(ed.nr_, 1) + " dB", true},
        {-ed.click_ / 24.0f, juce::String(ed.click_, 1) + " dB", false},
        {-ed.breath_ / 24.0f, juce::String(ed.breath_, 1) + " dB", false},
        {ed.open_, juce::String(juce::roundToInt(ed.open_ * 100)) + " %", false},
        {ed.vad_, juce::String(juce::roundToInt(ed.vad_ * 100)) + " %", false},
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
        for (float x = tr.getX(); x < tr.getX() + w; x += 8.0f) {
            g.setColour(c);
            g.fillRect(x, tr.getY(), 6.0f, tr.getHeight());
        }
        g.restoreState();
        g.setColour(c.withAlpha(0.12f));
        g.fillRect(tr.withWidth(w).expanded(0, 2));
        glowText(g, ms[i].val, F.monoF(10.5f), col::amber, {634, y + 1, 78, 16}, Justification::centredRight, 0.4f);
    }
}
