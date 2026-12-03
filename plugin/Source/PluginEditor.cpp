#include "PluginEditor.h"

PulseNS1Editor::PulseNS1Editor(PulseNS1Processor& p)
    : AudioProcessorEditor(&p), proc_(p), generic_(p) {
    addAndMakeVisible(generic_);
    setResizable(true, true);
    setSize(520, 520);
    startTimerHz(30);
}

void PulseNS1Editor::timerCallback() {
    const auto& m = proc_.meters();
    auto smooth = [](float& v, float target) { v += 0.35f * (target - v); };
    smooth(noiseRed_, m.noiseReductionDb.load());
    smooth(click_, m.clickGainDb.load());
    smooth(breath_, m.breathGainDb.load());
    smooth(open_, m.transientOpen.load());
    smooth(vad_, m.vad.load());
    smooth(in_, m.inputDb.load());
    smooth(out_, m.outputDb.load());
    for (int b = 0; b < vk::kNumBands; ++b) bands_[b] = m.bandGain[b].load();
    repaint(meterArea_);
}

void PulseNS1Editor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff1e1f22));
    auto r = meterArea_.reduced(8);
    g.setFont(13.0f);

    // Band gain display (32 RNNoise bands).
    auto spec = r.removeFromTop(70);
    g.setColour(juce::Colour(0xff2b2d31));
    g.fillRect(spec);
    const float bw = spec.getWidth() / (float)vk::kNumBands;
    g.setColour(juce::Colour(0xff4fa3e0));
    for (int b = 0; b < vk::kNumBands; ++b) {
        const float h = bands_[b] * spec.getHeight();
        g.fillRect(spec.getX() + b * bw + 1.0f, spec.getBottom() - h, bw - 2.0f, h);
    }
    g.setColour(juce::Colours::white.withAlpha(0.6f));
    g.drawText("band gains (100 Hz .. 17.8 kHz)", spec.reduced(4), juce::Justification::topLeft);
    r.removeFromTop(6);

    auto row = [&](const juce::String& name, float frac, const juce::String& value, juce::Colour c) {
        auto line = r.removeFromTop(18);
        g.setColour(juce::Colours::white.withAlpha(0.8f));
        g.drawText(name, line.removeFromLeft(120), juce::Justification::centredLeft);
        g.drawText(value, line.removeFromRight(80), juce::Justification::centredRight);
        g.setColour(juce::Colour(0xff2b2d31));
        g.fillRect(line.reduced(2));
        g.setColour(c);
        g.fillRect(line.reduced(2).withWidth((int)(juce::jlimit(0.0f, 1.0f, frac) * line.reduced(2).getWidth())));
        r.removeFromTop(3);
    };
    auto lvl = [](float db) { return (db + 60.0f) / 60.0f; };
    row("Input", lvl(in_), juce::String(in_, 1) + " dB", juce::Colour(0xff7cc47f));
    row("Output", lvl(out_), juce::String(out_, 1) + " dB", juce::Colour(0xff7cc47f));
    row("Noise reduction", noiseRed_ / 60.0f, juce::String(noiseRed_, 1) + " dB", juce::Colour(0xff4fa3e0));
    row("Click", -click_ / 24.0f, juce::String(click_, 1) + " dB", juce::Colour(0xffe0a84f));
    row("Breath", -breath_ / 24.0f, juce::String(breath_, 1) + " dB", juce::Colour(0xffe07b4f));
    row("Transient pass", open_, juce::String((int)(open_ * 100)) + " %", juce::Colour(0xffc9c9c9));
    row("Voice (VAD)", vad_, juce::String((int)(vad_ * 100)) + " %", juce::Colour(0xffb07ce0));
}

void PulseNS1Editor::resized() {
    auto r = getLocalBounds();
    meterArea_ = r.removeFromBottom(250);
    generic_.setBounds(r);
}
