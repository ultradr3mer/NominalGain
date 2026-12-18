#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"

#include <optional>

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
    driveParam = apvts.getRawParameterValue ("drive");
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
    unisonVoicesParam = apvts.getRawParameterValue ("unisonVoices");
    unisonDetuneParam = apvts.getRawParameterValue ("unisonDetune");
    stereoSpreadParam = apvts.getRawParameterValue ("stereoSpread");
    midLayerMixParam = apvts.getRawParameterValue ("midLayerMix");
    pitchEnvAmountParam = apvts.getRawParameterValue ("pitchEnvAmount");
    pitchEnvDecayParam = apvts.getRawParameterValue ("pitchEnvDecay");
    lfoRateParam = apvts.getRawParameterValue ("lfoRate");
    lfoToPitchParam = apvts.getRawParameterValue ("lfoToPitch");
    lfoToFilterParam = apvts.getRawParameterValue ("lfoToFilter");
    reverbLowCutParam = apvts.getRawParameterValue ("reverbLowCut");
    delayEnabledParam = apvts.getRawParameterValue ("delayEnabled");
    delayDivisionParam = apvts.getRawParameterValue ("delayDivision");
    delayFeedbackParam = apvts.getRawParameterValue ("delayFeedback");
    delayMixParam = apvts.getRawParameterValue ("delayMix");
    sidechainEnabledParam = apvts.getRawParameterValue ("sidechainEnabled");
    sidechainDepthParam = apvts.getRawParameterValue ("sidechainDepth");
    tempoParam = apvts.getRawParameterValue ("tempo");
    tempoSourceParam = apvts.getRawParameterValue ("tempoSource");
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
        juce::ParameterID { "drive", 1 },
        "Drive",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.drive));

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

    // Unison / supersaw
    params.push_back (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "unisonVoices", 1 },
        "Unison Voices",
        1, nominalgain::dsp::Voice::maxUnisonVoices,
        defaults.unisonVoices));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "unisonDetune", 1 },
        "Unison Detune",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.unisonDetune));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "stereoSpread", 1 },
        "Stereo Spread",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.stereoSpread));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "midLayerMix", 1 },
        "Mid Layer",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.midLayerMix));

    // Modulation: pitch envelope (note-on pitch drop) and the shared sine LFO.
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "pitchEnvAmount", 1 },
        "Pitch Env Amount",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f, 0.5f),
        defaults.pitchEnvSemitones,
        juce::AudioParameterFloatAttributes().withLabel ("st")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "pitchEnvDecay", 1 },
        "Pitch Env Decay",
        juce::NormalisableRange<float> (5.0f, 150.0f, 0.5f, 0.5f),
        defaults.pitchEnvDecayMs,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lfoRate", 1 },
        "LFO Rate",
        juce::NormalisableRange<float> (0.2f, 15.0f, 0.05f, 0.5f),
        defaults.lfoRateHz,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lfoToPitch", 1 },
        "LFO to Pitch",
        juce::NormalisableRange<float> (0.0f, 50.0f, 0.1f, 0.5f),
        defaults.lfoToPitchCents,
        juce::AudioParameterFloatAttributes().withLabel ("ct")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lfoToFilter", 1 },
        "LFO to Filter",
        juce::NormalisableRange<float> (0.0f, 1.5f, 0.01f, 0.5f),
        defaults.lfoToFilterOct,
        juce::AudioParameterFloatAttributes().withLabel ("oct")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "reverbLowCut", 1 },
        "Reverb Low Cut",
        juce::NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.5f),
        defaults.reverbLowCutHz,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    // Delay
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "delayEnabled", 1 },
        "Delay On",
        defaults.delayEnabled));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "delayDivision", 1 },
        "Delay Time",
        juce::StringArray { "1/8", "3/16 (dotted 1/8)", "1/4" },
        static_cast<int> (defaults.delayDivision)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "delayFeedback", 1 },
        "Delay Feedback",
        juce::NormalisableRange<float> (0.0f, 0.85f, 0.01f),
        defaults.delayFeedback));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "delayMix", 1 },
        "Delay Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f),
        defaults.delayMix));

    // Sidechain
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "sidechainEnabled", 1 },
        "Sidechain On",
        defaults.sidechainEnabled));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "sidechainDepth", 1 },
        "Sidechain Depth",
        juce::NormalisableRange<float> (0.0f, 0.85f, 0.01f),
        defaults.sidechainDepth));

    // Tempo
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tempo", 1 },
        "Tempo",
        juce::NormalisableRange<float> (40.0f, 300.0f, 0.1f),
        defaults.tempoBpm,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "tempoSource", 1 },
        "Tempo Source",
        juce::StringArray { "Auto", "Manual" },
        0));

    return { params.begin(), params.end() };
}

void NominalGainAudioProcessor::setParamValue (const juce::String& paramId, float plainValue)
{
    if (auto* param = apvts.getParameter (paramId))
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

nominalgain::dsp::SynthParameters NominalGainAudioProcessor::getFactoryPreset (int index) noexcept
{
    switch (index)
    {
        case 1:  return nominalgain::dsp::SynthParameters::openSaw();
        case 2:  return nominalgain::dsp::SynthParameters::tranceSupersaw();
        case 3:  return nominalgain::dsp::SynthParameters::hardPluck();
        case 4:  return nominalgain::dsp::SynthParameters::wideDriveLead();
        default: return nominalgain::dsp::SynthParameters::referencePluck();
    }
}

void NominalGainAudioProcessor::applyPreset (int index)
{
    currentProgramIndex = juce::jlimit (0, kNumFactoryPresets - 1, index);
    applySynthParameters (getFactoryPreset (currentProgramIndex));
}

void NominalGainAudioProcessor::applySynthParameters (const nominalgain::dsp::SynthParameters& preset)
{
    setParamValue ("waveform", static_cast<float> (static_cast<int> (preset.waveform)));
    setParamValue ("filterType", static_cast<float> (static_cast<int> (preset.filterType)));
    setParamValue ("cutoff", preset.cutoffHz);
    setParamValue ("resonance", preset.resonance);
    setParamValue ("filterEnvAmount", preset.filterEnvOctaves);
    setParamValue ("velocityToFilter", preset.velocityToFilter);
    setParamValue ("drive", preset.drive);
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
    setParamValue ("unisonVoices", static_cast<float> (preset.unisonVoices));
    setParamValue ("unisonDetune", preset.unisonDetune);
    setParamValue ("stereoSpread", preset.stereoSpread);
    setParamValue ("midLayerMix", preset.midLayerMix);
    setParamValue ("pitchEnvAmount", preset.pitchEnvSemitones);
    setParamValue ("pitchEnvDecay", preset.pitchEnvDecayMs);
    setParamValue ("lfoRate", preset.lfoRateHz);
    setParamValue ("lfoToPitch", preset.lfoToPitchCents);
    setParamValue ("lfoToFilter", preset.lfoToFilterOct);
    setParamValue ("reverbLowCut", preset.reverbLowCutHz);
    setParamValue ("delayEnabled", preset.delayEnabled ? 1.0f : 0.0f);
    setParamValue ("delayDivision", static_cast<float> (static_cast<int> (preset.delayDivision)));
    setParamValue ("delayFeedback", preset.delayFeedback);
    setParamValue ("delayMix", preset.delayMix);
    setParamValue ("sidechainEnabled", preset.sidechainEnabled ? 1.0f : 0.0f);
    setParamValue ("sidechainDepth", preset.sidechainDepth);
    // "tempo" is deliberately not applied: it is a session setting, not part of a sound.
}

void NominalGainAudioProcessor::pushNogToPlayer (bool keepPlayhead)
{
    // Keep the playhead only if the pattern is what is already playing.
    const bool keep = keepPlayhead && isNogActiveInPlayer();
    nogBpm.store (nogSequence.bpm, std::memory_order_relaxed);
    nogPlayerVersion.store (midiFilePlayer.loadFromNog (nogSequence, nogName, keep), std::memory_order_release);

    // An emptied pattern must not leave the player "playing" silently and restart on the next note.
    if (! midiFilePlayer.hasPlayableSequence())
        midiFilePlayer.stop();
}

bool NominalGainAudioProcessor::isNogActiveInPlayer() const noexcept
{
    const auto version = nogPlayerVersion.load (std::memory_order_acquire);
    return version != 0 && midiFilePlayer.getActiveSequenceVersion() == version;
}

NominalGainAudioProcessor::TempoOrigin NominalGainAudioProcessor::getEffectiveTempoOrigin() const noexcept
{
    if (static_cast<int> (tempoSourceParam->load (std::memory_order_relaxed)) == 1)
        return TempoOrigin::manual;
    if (lastHostBpm.load (std::memory_order_relaxed) > 0.0)
        return TempoOrigin::host;
    if (isNogActiveInPlayer())
        return TempoOrigin::pattern;
    return TempoOrigin::manual;
}

double NominalGainAudioProcessor::getEffectiveTempoBpm() const noexcept
{
    double bpm = static_cast<double> (tempoParam->load (std::memory_order_relaxed));
    switch (getEffectiveTempoOrigin())
    {
        case TempoOrigin::host:    bpm = lastHostBpm.load (std::memory_order_relaxed); break;
        case TempoOrigin::pattern: bpm = nogBpm.load (std::memory_order_relaxed); break;
        case TempoOrigin::manual:  break;
    }
    return juce::jlimit (40.0, 300.0, bpm);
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
    p.drive = driveParam->load (std::memory_order_relaxed);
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
    p.unisonVoices = juce::jlimit (1, nominalgain::dsp::Voice::maxUnisonVoices,
                                   static_cast<int> (std::lround (unisonVoicesParam->load (std::memory_order_relaxed))));
    p.unisonDetune = unisonDetuneParam->load (std::memory_order_relaxed);
    p.stereoSpread = stereoSpreadParam->load (std::memory_order_relaxed);
    p.midLayerMix = midLayerMixParam->load (std::memory_order_relaxed);
    p.pitchEnvSemitones = pitchEnvAmountParam->load (std::memory_order_relaxed);
    p.pitchEnvDecayMs = pitchEnvDecayParam->load (std::memory_order_relaxed);
    p.lfoRateHz = lfoRateParam->load (std::memory_order_relaxed);
    p.lfoToPitchCents = lfoToPitchParam->load (std::memory_order_relaxed);
    p.lfoToFilterOct = lfoToFilterParam->load (std::memory_order_relaxed);
    p.reverbLowCutHz = reverbLowCutParam->load (std::memory_order_relaxed);
    p.delayEnabled = delayEnabledParam->load (std::memory_order_relaxed) >= 0.5f;
    p.delayDivision = static_cast<nominalgain::dsp::DelayDivision> (
        juce::jlimit (0, 2, static_cast<int> (delayDivisionParam->load (std::memory_order_relaxed))));
    p.delayFeedback = delayFeedbackParam->load (std::memory_order_relaxed);
    p.delayMix = delayMixParam->load (std::memory_order_relaxed);
    p.sidechainEnabled = sidechainEnabledParam->load (std::memory_order_relaxed) >= 0.5f;
    p.sidechainDepth = sidechainDepthParam->load (std::memory_order_relaxed);
    p.tempoBpm = tempoParam->load (std::memory_order_relaxed);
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
    auto params = readParametersFromAtomics();
    params.tempoBpm = static_cast<float> (getEffectiveTempoBpm());
    // Amp release + delay repeats + reverb T60 (minus the renderer's 0.1 s safety margin).
    return std::max (0.0, nominalgain::dsp::SequenceRenderer::estimateTailSeconds (params) - 0.1);
}

int NominalGainAudioProcessor::getNumPrograms()
{
    return kNumFactoryPresets;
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
    switch (index)
    {
        case 1:  return "Open Saw";
        case 2:  return "Trance Supersaw";
        case 3:  return "Hard Pluck";
        case 4:  return "Wide Drive Lead";
        default: return "Reference Pluck";
    }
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

    // Tempo + beat phase for delay and sidechain: host transport first, then the Piano Roll pattern.
    double hostBpm = 0.0;
    std::optional<double> hostPpq;
    if (auto* hostPlayHead = getPlayHead())
    {
        if (const auto position = hostPlayHead->getPosition())
        {
            if (const auto bpm = position->getBpm())
                hostBpm = *bpm > 0.0 ? *bpm : 0.0;
            if (const auto ppq = position->getPpqPosition(); ppq && position->getIsPlaying())
                hostPpq = *ppq;
        }
    }
    lastHostBpm.store (hostBpm, std::memory_order_relaxed);

    const bool autoTempo = static_cast<int> (tempoSourceParam->load (std::memory_order_relaxed)) == 0;
    const bool nogPlaying = isNogActiveInPlayer() && midiFilePlayer.isPlaying();
    const double playerPositionSeconds = midiFilePlayer.getPositionSeconds(); // = start of this block

    auto params = readParametersFromAtomics();
    params.tempoBpm = static_cast<float> (getEffectiveTempoBpm());
    if (autoTempo)
    {
        if (hostBpm > 0.0)
        {
            if (hostPpq.has_value())
                synthEngine.setBeatPosition (*hostPpq);
        }
        else if (nogPlaying)
        {
            synthEngine.setBeatPosition (playerPositionSeconds * nogBpm.load (std::memory_order_relaxed) / 60.0);
        }
    }

    midiFilePlayer.fillMidiBuffer (midiMessages, buffer.getNumSamples());
    keyboardState.processNextMidiBuffer (midiMessages, 0, buffer.getNumSamples(), true);
    synthEngine.setParameters (params);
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
                nogBpm.store (nogSequence.bpm, std::memory_order_relaxed);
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
