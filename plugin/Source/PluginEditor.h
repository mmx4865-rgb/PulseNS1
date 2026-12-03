#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

// Temporary editor: the generic parameter list plus a strip of live meters.
// Replace this with the real UI; everything it needs is in
// PulseNS1Processor::state() (parameters) and PulseNS1Processor::meters().
class PulseNS1Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PulseNS1Editor(PulseNS1Processor&);
    ~PulseNS1Editor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    PulseNS1Processor& proc_;
    juce::GenericAudioProcessorEditor generic_;
    juce::Rectangle<int> meterArea_;

    float noiseRed_ = 0, click_ = 0, breath_ = 0, open_ = 0, vad_ = 0, in_ = -120, out_ = -120;
    float bands_[vk::kNumBands] = {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PulseNS1Editor)
};
