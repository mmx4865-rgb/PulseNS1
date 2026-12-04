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

class PulseNS1Processor : public juce::AudioProcessor,
                          private juce::AudioProcessorValueTreeState::Listener {
public:
    PulseNS1Processor();
    ~PulseNS1Processor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Host-side bypass (hosts that bypass without our bypass parameter): stay on the
    // same delay path so a 5 ms latency stays compensated and nothing jumps.
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.02; } // filter ring-out

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // For the UI: parameters and live meters.
    juce::AudioProcessorValueTreeState& state() { return apvts_; }
    const vk::Meters& meters() const { return denoiser_.meters(); }

    // Editor settings saved with the session. Kept as atomics (not written to the
    // parameter ValueTree from the UI) so hosts that save state from another
    // thread never race with the editor.
    std::atomic<int> uiTheme{0};
    std::atomic<float> uiZoom{1.0f};

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorParameter* getBypassParameter() const override;

private:
    vk::Params readParams() const;
    // Latency Mode changed (any thread): report the new latency right away, so a
    // host that is not processing (transport stopped, offline FX) updates its PDC.
    void parameterChanged(const juce::String& id, float value) override;
    void run(juce::AudioBuffer<float>&, bool forceDry);

    juce::AudioProcessorValueTreeState apvts_;
    vk::Denoiser denoiser_;
    std::atomic<int> reportedLatency_{-1};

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
