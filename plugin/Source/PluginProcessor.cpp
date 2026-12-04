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
    apvts_.addParameterListener(ParamID::latencyMode, this);
}

PulseNS1Processor::~PulseNS1Processor() {
    apvts_.removeParameterListener(ParamID::latencyMode, this);
}

void PulseNS1Processor::parameterChanged(const juce::String&, float value) {
    const double sr = getSampleRate();
    if (sr <= 0.0) return; // not prepared yet: prepareToPlay reports it
    const int lat = value > 0.5f ? vk::Denoiser::lowLatencySamples(sr) : 0;
    if (reportedLatency_.exchange(lat) != lat) setLatencySamples(lat);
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
    // Some hosts re-activate the plug-in from the UI thread while their audio thread
    // is still calling process() (e.g. OBS / StudioPulse when the latency changes).
    // The JUCE wrapper holds the callback lock around processBlock, so taking it here
    // keeps the buffers from being re-allocated under a running process call.
    const juce::ScopedLock sl(getCallbackLock());
    // Parameters first: prepare() resets the smoothers (mix / bypass) to them, so
    // processing starts at the current setting instead of ramping from defaults
    // (bypass at playback start was not dry for ~80 ms).
    denoiser_.setParams(readParams());
    denoiser_.prepare(sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    reportedLatency_ = denoiser_.getLatencySamples();
    setLatencySamples(reportedLatency_.load());
}

bool PulseNS1Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    // Same layout in and out, 1..8 channels (mono, stereo, and the surround
    // layouts OBS / StudioPulse use when its audio is set to 2.1 .. 7.1: a host
    // that cannot set its own layout refuses to load the plug-in), plus
    // mono -> stereo (mono mic on a stereo track: Studio One, Cubase, FL Studio).
    // All channels share one set of gains, so the image is kept.
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const int n = out.size();
    if (n < 1 || n > 8 || out.isDisabled()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void PulseNS1Processor::run(juce::AudioBuffer<float>& buffer, bool forceDry) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = juce::jmin(getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = juce::jmin(getTotalNumOutputChannels(), buffer.getNumChannels());
    if (n <= 0 || numOut <= 0) return;
    if (numIn == 0) {
        buffer.clear();
        return;
    }
    // mono in, stereo out: process both outputs from the mono input
    for (int c = numIn; c < numOut; ++c) buffer.copyFrom(c, 0, buffer, 0, 0, n);

    auto prm = readParams();
    if (forceDry) prm.mix = 0.0f;
    denoiser_.setParams(prm);
    const int lat = denoiser_.getLatencySamples();
    if (reportedLatency_.exchange(lat) != lat) setLatencySamples(lat);
    denoiser_.process(buffer.getArrayOfWritePointers(), numOut, n);
}

void PulseNS1Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run(buffer, false); }

void PulseNS1Processor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run(buffer, true); }

juce::AudioProcessorParameter* PulseNS1Processor::getBypassParameter() const {
    return apvts_.getParameter(ParamID::bypass);
}

juce::AudioProcessorEditor* PulseNS1Processor::createEditor() {
    return new PulseNS1Editor(*this);
}

void PulseNS1Processor::getStateInformation(juce::MemoryBlock& destData) {
    auto st = apvts_.copyState(); // thread-safe copy
    st.setProperty("uiTheme", uiTheme.load(), nullptr);
    st.setProperty("uiZoom", (double)uiZoom.load(), nullptr);
    if (auto xml = st.createXml())
        copyXmlToBinary(*xml, destData);
}

void PulseNS1Processor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts_.state.getType())) {
            auto st = juce::ValueTree::fromXml(*xml);
            uiTheme = juce::jlimit(0, 3, (int)st.getProperty("uiTheme", uiTheme.load()));
            uiZoom = juce::jlimit(0.7f, 1.5f, (float)(double)st.getProperty("uiZoom", (double)uiZoom.load()));
            apvts_.replaceState(st);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new PulseNS1Processor();
}
