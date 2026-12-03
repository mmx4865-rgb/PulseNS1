#include "PluginEditor.h"

using namespace ui;

namespace {
const char* kIds[kNumCtl] = {ParamID::reduction, ParamID::clickReduction, ParamID::clickThreshold, ParamID::breathLevel,
                             ParamID::mix};
const juce::Identifier kThemeProp{"uiTheme"}, kZoomProp{"uiZoom"};
} // namespace

PulseNS1Editor::PulseNS1Editor(PulseNS1Processor& p)
    : AudioProcessorEditor(&p), proc_(p),
      breath_(skin_, p.state(), ParamID::breathControl, Key::Breath, "BREATH"),
      bypass_(skin_, p.state(), ParamID::bypass, Key::Bypass, "BYPASS"),
      latency_(skin_, p.state(), ParamID::latencyMode) {
    setLookAndFeel(&lnf_);

    const char* units[kNumCtl] = {"dB", "dB", "dBFS", "dB", "%"};
    const char* tips[kNumCtl] = {"잡음 억제량 — 드래그 / 휠 / 더블클릭 = 기본값", "클릭(키보드·마우스) 감쇠량",
                                 "이보다 작은 순간음은 클릭, 크면 박수로 보고 통과", "호흡을 말소리보다 최소 몇 dB 아래로 둘지",
                                 "원음/처리음 비율 (100% 권장)"};
    for (int i = 0; i < kNumCtl; ++i) {
        knobs_[i] = std::make_unique<Knob>(skin_, p.state(), kIds[i], i);
        knobs_[i]->setTooltip(kr(tips[i]));
        reads_[i] = std::make_unique<Readout>(skin_, *knobs_[i], units[i], i == kMix ? 0 : 1, i == kBreathLvl ? -1.0f : 1.0f);
        ctl_.knob[i] = knobs_[i].get();
        ctl_.read[i] = reads_[i].get();
    }
    ctl_.breath = &breath_;
    ctl_.bypass = &bypass_;
    ctl_.latency = &latency_;
    ctl_.picker = &picker_;
    breath_.setTooltip(kr("숨소리 제어: 켜면 큰 숨소리만 Breath Level 만큼 눌러 줌"));
    bypass_.setTooltip(kr("바이패스 (지연 시간은 그대로 유지)"));
    latency_.setTooltip(kr("Zero: 지연 0 / Low: 5 ms 미리보기로 클릭 판별이 더 정확"));

    addAndMakeVisible(panel_);
    panel_.addAndMakeVisible(bg_);
    panel_.addAndMakeVisible(liveLayer_);
    for (int i = 0; i < kNumCtl; ++i) panel_.addAndMakeVisible(*knobs_[i]);
    for (int i = 0; i < kNumCtl; ++i) panel_.addAndMakeVisible(*reads_[i]); // above knobs (D: centre of the ring)
    panel_.addAndMakeVisible(breath_);
    panel_.addAndMakeVisible(bypass_);
    panel_.addAndMakeVisible(latency_);
    panel_.addAndMakeVisible(picker_);
    picker_.onPick = [this](int i) { setTheme(i); };

    const auto& st = p.state().state;
    zoom_ = juce::jlimit(0.7f, 1.5f, (float)(double)st.getProperty(kZoomProp, 1.0));
    setResizable(true, true);
    setTheme(juce::jlimit(0, kNumThemes - 1, (int)st.getProperty(kThemeProp, 0)));
    startTimerHz(30);
}

PulseNS1Editor::~PulseNS1Editor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void PulseNS1Editor::setTheme(int index) {
    index = juce::jlimit(0, kNumThemes - 1, index);
    for (auto& r : reads_) r->cancel();
    themeObj_ = makeTheme(index);
    skin_.theme = themeObj_.get();
    themeIndex_ = index;
    picker_.current = index;
    proc_.state().state.setProperty(kThemeProp, index, nullptr);

    const auto n = nativeSize();
    panel_.setBounds(0, 0, n.x, n.y);
    bg_.setBounds(panel_.getLocalBounds());
    liveLayer_.setBounds(panel_.getLocalBounds());
    skin_.theme->layout(ctl_);
    for (auto* c : panel_.getChildren()) c->repaint();
    bg_.repaint();

    settingTheme_ = true;
    applySizeLimits();
    setSize(juce::roundToInt((float)n.x * zoom_), juce::roundToInt((float)n.y * zoom_));
    settingTheme_ = false;
    resized();
    repaint();
}

void PulseNS1Editor::applySizeLimits() {
    const auto n = nativeSize();
    setResizeLimits(n.x * 7 / 10, n.y * 7 / 10, n.x * 3 / 2, n.y * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio((double)n.x / n.y);
}

void PulseNS1Editor::paint(juce::Graphics& g) {
    g.fillAll(skin_.theme ? skin_.theme->windowColour() : juce::Colours::black);
}

void PulseNS1Editor::resized() {
    if (skin_.theme == nullptr) return;
    const auto n = nativeSize();
    const float s = (float)getWidth() / (float)n.x;
    panel_.setTransform(juce::AffineTransform::scale(s));
    if (!settingTheme_) {
        zoom_ = juce::jlimit(0.7f, 1.5f, s);
        proc_.state().state.setProperty(kZoomProp, zoom_, nullptr);
    }
}

ui::Readout* PulseNS1Editor::readoutFor(const juce::String& id) {
    for (int i = 0; i < kNumCtl; ++i)
        if (id == kIds[i]) return reads_[i].get();
    return nullptr;
}

ui::Knob* PulseNS1Editor::knobFor(const juce::String& id) {
    for (int i = 0; i < kNumCtl; ++i)
        if (id == kIds[i]) return knobs_[i].get();
    return nullptr;
}

void PulseNS1Editor::timerCallback() {
    const auto& m = proc_.meters();
    auto smooth = [](float& v, float t, float k = 0.4f) { v += k * (t - v); };
    for (int b = 0; b < ui::kBands && b < vk::kNumBands; ++b) smooth(live_.bands[b], m.bandGain[b].load(), 0.5f);
    // "PEAK · 1.1 s": hold the peak for 1.1 s, then fall
    auto hold = [](float v, float& h, int& t) {
        if (v >= h) { h = v; t = 33; }
        else if (t > 0) --t;
        else h = juce::jmax(v, h - 1.5f);
    };
    hold(m.inputDb.load(), live_.inDb, inHoldT_);
    hold(m.outputDb.load(), live_.outDb, outHoldT_);
    smooth(live_.nr, m.noiseReductionDb.load());
    smooth(live_.click, m.clickGainDb.load());
    smooth(live_.breath, m.breathGainDb.load());
    smooth(live_.open, m.transientOpen.load());
    smooth(live_.vad, m.vad.load());
    live_.nrMax = juce::jmax(1.0f, proc_.state().getRawParameterValue(ParamID::reduction)->load());
    liveLayer_.repaint(skin_.theme->liveArea());

    if (proc_.getSampleRate() != live_.sampleRate || proc_.getLatencySamples() != live_.latency) {
        live_.sampleRate = proc_.getSampleRate();
        live_.latency = proc_.getLatencySamples();
        bg_.repaint();
    }
}
