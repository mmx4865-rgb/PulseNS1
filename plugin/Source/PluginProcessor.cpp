#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout PulseNS1Processor::createLayout() {
    using namespace juce;
    APVTS::ParameterLayout l;
    auto db = [](float v, int) { return String(v, 1) + " dB"; };

    l.add(std::make_unique<AudioParameterFloat>(
        ParameterID{ParamID::reduction, 1}, "Noise Reduction",
        NormalisableRange<float>(0.0f, 60.0f, 0.1f), 30.0f,
        AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(db)));
    l.add(std::make_unique<AudioParameterFloat>(
        ParameterID{ParamID::clickReduction, 1}, "Click Reduction",
        NormalisableRange<float>(0.0f, 24.0f, 0.1f), 8.0f,
        AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(db)));
    l.add(std::make_unique<AudioParameterFloat>(
        ParameterID{ParamID::clickThreshold, 1}, "Click Threshold",
        NormalisableRange<float>(-60.0f, 0.0f, 0.1f), -30.0f,
        AudioParameterFloatAttributes().withLabel("dBFS").withStringFromValueFunction(
            [](float v, int) { return String(v, 1) + " dBFS"; })));
    l.add(std::make_unique<AudioParameterBool>(
        ParameterID{ParamID::breathControl, 1}, "Breath Control", true));
    l.add(std::make_unique<AudioParameterFloat>(
        ParameterID{ParamID::breathLevel, 1}, "Breath Level",
        NormalisableRange<float>(0.0f, 30.0f, 0.1f), 12.0f,
        AudioParameterFloatAttributes().withLabel("dB below speech").withStringFromValueFunction(
            [](float v, int) { return "-" + String(v, 1) + " dB"; })));
    l.add(std::make_unique<AudioParameterFloat>(
        ParameterID{ParamID::mix, 1}, "Mix",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withLabel("%").withStringFromValueFunction(
            [](float v, int) { return String(v, 0) + " %"; })));
    l.add(std::make_unique<AudioParameterChoice>(
        ParameterID{ParamID::latencyMode, 1}, "Latency Mode",
        StringArray{"Zero (0 ms)", "Low (5 ms)"}, 0));
    l.add(std::make_unique<AudioParameterBool>(
        ParameterID{ParamID::bypass, 1}, "Bypass", false));
    return l;
}

PulseNS1Processor::PulseNS1Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "PulseNS1", createLayout()) {
    pReduction_ = apvts_.getRawParameterValue(ParamID::reduction);
    pClickRed_  = apvts_.getRawParameterValue(ParamID::clickReduction);
    pClickThr_  = apvts_.getRawParameterValue(ParamID::clickThreshold);
    pBreathOn_  = apvts_.getRawParameterValue(ParamID::breathControl);
    pBreathLvl_ = apvts_.getRawParameterValue(ParamID::breathLevel);
    pMix_       = apvts_.getRawParameterValue(ParamID::mix);
    pLatency_   = apvts_.getRawParameterValue(ParamID::latencyMode);
    pBypass_    = apvts_.getRawParameterValue(ParamID::bypass);
}

vk::Params PulseNS1Processor::readParams() const {
    vk::Params p;
    p.reductionDb      = pReduction_->load();
    p.clickReductionDb = pClickRed_->load();
    p.clickThresholdDb = pClickThr_->load();
    p.breathControl    = pBreathOn_->load() > 0.5f;
    p.breathLevelDb    = pBreathLvl_->load();
    p.mix              = pMix_->load() / 100.0f;
    p.lowLatencyMode   = pLatency_->load() > 0.5f;
    // Bypass = fully dry, but still through the look-ahead delay so the
    // reported latency stays valid and the detectors keep running.
    if (pBypass_->load() > 0.5f) p.mix = 0.0f;
    return p;
}

void PulseNS1Processor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    denoiser_.prepare(sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    denoiser_.setParams(readParams());
    reportedLatency_ = denoiser_.getLatencySamples();
    setLatencySamples(reportedLatency_);
}

bool PulseNS1Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void PulseNS1Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    for (int c = numIn; c < getTotalNumOutputChannels(); ++c)
        buffer.clear(c, 0, buffer.getNumSamples());

    denoiser_.setParams(readParams());
    const int lat = denoiser_.getLatencySamples();
    if (lat != reportedLatency_) {
        reportedLatency_ = lat;
        setLatencySamples(lat);
    }
    denoiser_.process(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
}

juce::AudioProcessorParameter* PulseNS1Processor::getBypassParameter() const {
    return apvts_.getParameter(ParamID::bypass);
}

juce::AudioProcessorEditor* PulseNS1Processor::createEditor() {
    return new PulseNS1Editor(*this);
}

void PulseNS1Processor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = apvts_.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void PulseNS1Processor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts_.state.getType()))
            apvts_.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new PulseNS1Processor();
}
