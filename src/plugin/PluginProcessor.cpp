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
    filterEnvAmountParam = apvts.getRawParameterValue ("filterEnvAmount");
    velocityToFilterParam = apvts.getRawParameterValue ("velocityToFilter");
    filterAttackParam = apvts.getRawParameterValue ("filterAttack");
    filterDecayParam = apvts.getRawParameterValue ("filterDecay");
    filterSustainParam = apvts.getRawParameterValue ("filterSustain");
    filterReleaseParam = apvts.getRawParameterValue ("filterRelease");
    ampAttackParam = apvts.getRawParameterValue ("ampAttack");
    ampDecayParam = apvts.getRawParameterValue ("ampDecay");
    ampSustainParam = apvts.getRawParameterValue ("ampSustain");
    ampReleaseParam = apvts.getRawParameterValue ("ampRelease");
    reverbEnabledParam = apvts.getRawParameterValue ("reverbEnabled");
    reverbMixParam = apvts.getRawParameterValue ("reverbMix");
    reverbSizeParam = apvts.getRawParameterValue ("reverbSize");
    outputGainParam = apvts.getRawParameterValue ("outputGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout NominalGainAudioProcessor::createParameterLayout()
{
    const auto defaults = nominalgain::dsp::SynthParameters::referencePluck();
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "waveform", 1 },
        "Waveform",
        juce::StringArray { "Saw", "Square" },
        static_cast<int> (defaults.waveform)));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "filterType", 1 },
        "Filter Type",
        juce::StringArray { "Ladder", "SVF" },
        static_cast<int> (defaults.filterType)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "cutoff", 1 },
        "Cutoff",
        juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f, 0.25f),
        defaults.cutoffHz,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "resonance", 1 },
        "Resonance",
        juce::NormalisableRange<float> (0.0f, 0.95f, 0.01f),
        defaults.resonance));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "filterEnvAmount", 1 },
        "Filter Env",
        juce::NormalisableRange<float> (-4.0f, 6.0f, 0.05f),
        defaults.filterEnvOctaves,
        juce::AudioParameterFloatAttributes().withLabel ("oct")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "velocityToFilter", 1 },
        "Vel -> Filter",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.velocityToFilter));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "filterAttack", 1 },
        "Filter Attack",
        juce::NormalisableRange<float> (1.0f, 2000.0f, 0.5f, 0.35f),
        defaults.filterAttackMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "filterDecay", 1 },
        "Filter Decay",
        juce::NormalisableRange<float> (5.0f, 3000.0f, 1.0f, 0.35f),
        defaults.filterDecayMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "filterSustain", 1 },
        "Filter Sustain",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.filterSustain));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "filterRelease", 1 },
        "Filter Release",
        juce::NormalisableRange<float> (2.0f, 3000.0f, 1.0f, 0.35f),
        defaults.filterReleaseMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampAttack", 1 },
        "Amp Attack",
        juce::NormalisableRange<float> (1.0f, 2000.0f, 0.5f, 0.35f),
        defaults.ampAttackMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampDecay", 1 },
        "Amp Decay",
        juce::NormalisableRange<float> (5.0f, 3000.0f, 1.0f, 0.35f),
        defaults.ampDecayMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampSustain", 1 },
        "Amp Sustain",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.ampSustain));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ampRelease", 1 },
        "Amp Release",
        juce::NormalisableRange<float> (2.0f, 3000.0f, 1.0f, 0.35f),
        defaults.ampReleaseMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "reverbEnabled", 1 },
        "Reverb On",
        defaults.reverbEnabled));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "reverbMix", 1 },
        "Reverb Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.reverbMix));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "reverbSize", 1 },
        "Reverb Size",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.reverbSize));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 },
        "Output Gain",
        juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f),
        defaults.outputGainDb,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return { params.begin(), params.end() };
}

void NominalGainAudioProcessor::setParamValue (const juce::String& paramId, float plainValue)
{
    if (auto* param = apvts.getParameter (paramId))
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

void NominalGainAudioProcessor::applyPreset (int index)
{
    const auto preset = (index == 1)
                            ? nominalgain::dsp::SynthParameters::openSaw()
                            : nominalgain::dsp::SynthParameters::referencePluck();

    currentProgramIndex = (index == 1) ? 1 : 0;
    applySynthParameters (preset);
}

void NominalGainAudioProcessor::applySynthParameters (const nominalgain::dsp::SynthParameters& preset)
{
    setParamValue ("waveform", static_cast<float> (static_cast<int> (preset.waveform)));
    setParamValue ("filterType", static_cast<float> (static_cast<int> (preset.filterType)));
    setParamValue ("cutoff", preset.cutoffHz);
    setParamValue ("resonance", preset.resonance);
    setParamValue ("filterEnvAmount", preset.filterEnvOctaves);
    setParamValue ("velocityToFilter", preset.velocityToFilter);
    setParamValue ("filterAttack", preset.filterAttackMs);
    setParamValue ("filterDecay", preset.filterDecayMs);
    setParamValue ("filterSustain", preset.filterSustain);
    setParamValue ("filterRelease", preset.filterReleaseMs);
    setParamValue ("ampAttack", preset.ampAttackMs);
    setParamValue ("ampDecay", preset.ampDecayMs);
    setParamValue ("ampSustain", preset.ampSustain);
    setParamValue ("ampRelease", preset.ampReleaseMs);
    setParamValue ("reverbEnabled", preset.reverbEnabled ? 1.0f : 0.0f);
    setParamValue ("reverbMix", preset.reverbMix);
    setParamValue ("reverbSize", preset.reverbSize);
    setParamValue ("outputGain", preset.outputGainDb);
}

void NominalGainAudioProcessor::pushNogToPlayer (bool keepPlayhead)
{
    // Keep the playhead only if the pattern is what is already playing.
    const bool keep = keepPlayhead && isNogActiveInPlayer();
    nogPlayerVersion = midiFilePlayer.loadFromNog (nogSequence, nogName, keep);

    // An emptied pattern must not leave the player "playing" silently and restart on the next note.
    if (! midiFilePlayer.hasPlayableSequence())
        midiFilePlayer.stop();
}

bool NominalGainAudioProcessor::isNogActiveInPlayer() const noexcept
{
    return nogPlayerVersion != 0 && midiFilePlayer.getActiveSequenceVersion() == nogPlayerVersion;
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
    p.filterEnvOctaves = filterEnvAmountParam->load (std::memory_order_relaxed);
    p.velocityToFilter = velocityToFilterParam->load (std::memory_order_relaxed);
    p.filterAttackMs = filterAttackParam->load (std::memory_order_relaxed);
    p.filterDecayMs = filterDecayParam->load (std::memory_order_relaxed);
    p.filterSustain = filterSustainParam->load (std::memory_order_relaxed);
    p.filterReleaseMs = filterReleaseParam->load (std::memory_order_relaxed);
    p.ampAttackMs = ampAttackParam->load (std::memory_order_relaxed);
    p.ampDecayMs = ampDecayParam->load (std::memory_order_relaxed);
    p.ampSustain = ampSustainParam->load (std::memory_order_relaxed);
    p.ampReleaseMs = ampReleaseParam->load (std::memory_order_relaxed);
    p.reverbEnabled = reverbEnabledParam->load (std::memory_order_relaxed) >= 0.5f;
    p.reverbMix = reverbMixParam->load (std::memory_order_relaxed);
    p.reverbSize = reverbSizeParam->load (std::memory_order_relaxed);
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
    const double releaseSec = ampReleaseParam->load (std::memory_order_relaxed) / 1000.0;
    if (reverbEnabledParam->load (std::memory_order_relaxed) < 0.5f)
        return releaseSec;

    // juce::Reverb (Freeverb) comb feedback = 0.7 + 0.28 * roomSize with ~30 ms comb loops;
    // estimate the -60 dB decay time from that.
    const double feedback = 0.7 + 0.28 * juce::jlimit (0.0f, 1.0f, reverbSizeParam->load (std::memory_order_relaxed));
    const double reverbT60 = 0.03 * std::log (1.0e-3) / std::log (feedback);
    return releaseSec + reverbT60;
}

int NominalGainAudioProcessor::getNumPrograms()
{
    return 2;
}

int NominalGainAudioProcessor::getCurrentProgram()
{
    return currentProgramIndex;
}

void NominalGainAudioProcessor::setCurrentProgram (int index)
{
    applyPreset (index);
}

const juce::String NominalGainAudioProcessor::getProgramName (int index)
{
    return index == 1 ? "Open Saw" : "Reference Pluck";
}

void NominalGainAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

void NominalGainAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    keyboardState.reset();
    midiFilePlayer.prepare (sampleRate);
    synthEngine.setParameters (readParametersFromAtomics());
    synthEngine.prepare (sampleRate, samplesPerBlock);
}

void NominalGainAudioProcessor::releaseResources()
{
    keyboardState.reset();
    midiFilePlayer.reset();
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

    midiFilePlayer.fillMidiBuffer (midiMessages, buffer.getNumSamples());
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
    auto state = apvts.copyState();
    state.setProperty ("nogSequence", nogSequence.toJsonString(), nullptr);
    state.setProperty ("nogName", nogName, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void NominalGainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xmlState = getXmlFromBinary (data, sizeInBytes))
    {
        if (xmlState->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xmlState);

            if (state.hasProperty ("nogSequence"))
            {
                if (auto restored = nominalgain::plugin::NogSequence::fromJsonString (state["nogSequence"].toString()))
                    nogSequence = std::move (*restored);
                nogName = state.getProperty ("nogName", "Untitled.nog").toString();
                state.removeProperty ("nogSequence", nullptr);
                state.removeProperty ("nogName", nullptr);
            }

            apvts.replaceState (state);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NominalGainAudioProcessor();
}
