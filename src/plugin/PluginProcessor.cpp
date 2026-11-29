#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"

NominalGainAudioProcessor::NominalGainAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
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
    synthEngine.prepare (sampleRate, samplesPerBlock);
}

void NominalGainAudioProcessor::releaseResources()
{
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
    juce::ignoreUnused (destData);
}

void NominalGainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::ignoreUnused (data, sizeInBytes);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NominalGainAudioProcessor();
}
