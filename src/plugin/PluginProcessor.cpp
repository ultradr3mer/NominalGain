#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"

NominalGainAudioProcessor::NominalGainAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    waveformParam = apvts.getRawParameterValue ("waveform");
    filterTypeParam = apvts.getRawParameterValue ("filterType");
    cutoffParam = apvts.getRawParameterValue ("cutoff");
    resonanceParam = apvts.getRawParameterValue ("resonance");
    ampAttackParam = apvts.getRawParameterValue ("ampAttack");
    ampDecayParam = apvts.getRawParameterValue ("ampDecay");
    ampSustainParam = apvts.getRawParameterValue ("ampSustain");
    ampReleaseParam = apvts.getRawParameterValue ("ampRelease");
    outputGainParam = apvts.getRawParameterValue ("outputGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout NominalGainAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "waveform", 1 },
        "Waveform",
        juce::StringArray { "Saw", "Square" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "filterType", 1 },
        "Filter Type",
        juce::StringArray { "Ladder", "SVF" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "cutoff", 1 },
        "Cutoff",
        juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f, 0.25f),
        6000.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "resonance", 1 },
        "Resonance",
        juce::NormalisableRange<float> (0.0f, 0.95f, 0.01f),
        0.15f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampAttack", 1 },
        "Amp Attack",
        juce::NormalisableRange<float> (1.0f, 2000.0f, 0.5f, 0.35f),
        2.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampDecay", 1 },
        "Amp Decay",
        juce::NormalisableRange<float> (5.0f, 3000.0f, 1.0f, 0.35f),
        260.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampSustain", 1 },
        "Amp Sustain",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        0.20f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampRelease", 1 },
        "Amp Release",
        juce::NormalisableRange<float> (2.0f, 3000.0f, 1.0f, 0.35f),
        80.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 },
        "Output Gain",
        juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f),
        -6.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return { params.begin(), params.end() };
}

nominalgain::dsp::SynthParameters NominalGainAudioProcessor::readParametersFromAtomics() const noexcept
{
    nominalgain::dsp::SynthParameters p;
    p.waveform = static_cast<int> (waveformParam->load (std::memory_order_relaxed)) == 1
                     ? nominalgain::dsp::Waveform::square
                     : nominalgain::dsp::Waveform::saw;
    p.filterType = static_cast<int> (filterTypeParam->load (std::memory_order_relaxed)) == 1
                       ? nominalgain::dsp::FilterType::svf
                       : nominalgain::dsp::FilterType::ladder;
    p.cutoffHz = cutoffParam->load (std::memory_order_relaxed);
    p.resonance = resonanceParam->load (std::memory_order_relaxed);
    p.ampAttackMs = ampAttackParam->load (std::memory_order_relaxed);
    p.ampDecayMs = ampDecayParam->load (std::memory_order_relaxed);
    p.ampSustain = ampSustainParam->load (std::memory_order_relaxed);
    p.ampReleaseMs = ampReleaseParam->load (std::memory_order_relaxed);
    p.outputGainDb = outputGainParam->load (std::memory_order_relaxed);
    return p;
}

const juce::String NominalGainAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool NominalGainAudioProcessor::acceptsMidi() const
{
    return true;
}

bool NominalGainAudioProcessor::producesMidi() const
{
    return false;
}

bool NominalGainAudioProcessor::isMidiEffect() const
{
    return false;
}

double NominalGainAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int NominalGainAudioProcessor::getNumPrograms()
{
    return 1;
}

int NominalGainAudioProcessor::getCurrentProgram()
{
    return 0;
}

void NominalGainAudioProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String NominalGainAudioProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    return {};
}

void NominalGainAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

void NominalGainAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    keyboardState.reset();
    synthEngine.setParameters (readParametersFromAtomics());
    synthEngine.prepare (sampleRate, samplesPerBlock);
}

void NominalGainAudioProcessor::releaseResources()
{
    keyboardState.reset();
    synthEngine.reset();
}

bool NominalGainAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void NominalGainAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const auto totalNumInputChannels = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    keyboardState.processNextMidiBuffer (midiMessages, 0, buffer.getNumSamples(), true);
    synthEngine.setParameters (readParametersFromAtomics());
    synthEngine.process (buffer, midiMessages);
}

bool NominalGainAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* NominalGainAudioProcessor::createEditor()
{
    return new NominalGainAudioProcessorEditor (*this);
}

void NominalGainAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void NominalGainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xmlState = getXmlFromBinary (data, sizeInBytes))
    {
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NominalGainAudioProcessor();
}
