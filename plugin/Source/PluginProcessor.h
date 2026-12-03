#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "vk_denoiser.h"

namespace ParamID {
inline constexpr const char* reduction      = "reduction";
inline constexpr const char* clickReduction = "clickReduction";
inline constexpr const char* clickThreshold = "clickThreshold";
inline constexpr const char* breathControl  = "breathControl";
inline constexpr const char* breathLevel    = "breathLevel";
inline constexpr const char* mix            = "mix";
inline constexpr const char* latencyMode    = "latencyMode";
inline constexpr const char* bypass         = "bypass";
} // namespace ParamID

class PulseNS1Processor : public juce::AudioProcessor {
public:
    PulseNS1Processor();
    ~PulseNS1Processor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // For the UI: parameters and live meters.
    juce::AudioProcessorValueTreeState& state() { return apvts_; }
    const vk::Meters& meters() const { return denoiser_.meters(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorParameter* getBypassParameter() const override;

private:
    vk::Params readParams() const;

    juce::AudioProcessorValueTreeState apvts_;
    vk::Denoiser denoiser_;
    int reportedLatency_ = -1;

    std::atomic<float>* pReduction_ = nullptr;
    std::atomic<float>* pClickRed_ = nullptr;
    std::atomic<float>* pClickThr_ = nullptr;
    std::atomic<float>* pBreathOn_ = nullptr;
    std::atomic<float>* pBreathLvl_ = nullptr;
    std::atomic<float>* pMix_ = nullptr;
    std::atomic<float>* pLatency_ = nullptr;
    std::atomic<float>* pBypass_ = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PulseNS1Processor)
};
