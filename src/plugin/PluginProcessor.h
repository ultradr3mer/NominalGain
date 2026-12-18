#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/SynthEngine.h"
#include "plugin/MidiFilePlayer.h"
#include "plugin/NogSequence.h"

class NominalGainAudioProcessor final : public juce::AudioProcessor
{
public:
    NominalGainAudioProcessor();
    ~NominalGainAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Factory presets: 0 = Reference Pluck, 1 = Open Saw, 2 = Trance Supersaw, 3 = Hard Pluck, 4 = Wide Drive Lead. */
    static constexpr int kNumFactoryPresets = 5;
    static nominalgain::dsp::SynthParameters getFactoryPreset (int index) noexcept;
    void applyPreset (int index);
    void applySynthParameters (const nominalgain::dsp::SynthParameters& params);

    // Piano Roll pattern (UI/message thread only).
    nominalgain::plugin::NogSequence& getNogSequence() noexcept { return nogSequence; }
    const juce::String& getNogName() const noexcept { return nogName; }
    void setNogName (const juce::String& name) { nogName = name; }
    /** Publishes the current pattern to the MIDI player (keepPlayhead = live edit while playing). */
    void pushNogToPlayer (bool keepPlayhead);
    /** True while the player's active sequence is the Piano Roll pattern (not a loaded .mid). */
    bool isNogActiveInPlayer() const noexcept;

    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts; }
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }
    nominalgain::plugin::MidiFilePlayer& getMidiFilePlayer() noexcept { return midiFilePlayer; }
    nominalgain::dsp::SynthParameters getParametersSnapshot() const noexcept { return readParametersFromAtomics(); }

    /**
     * Tempo used by delay and sidechain. "Auto" source: the host's BPM if it reports one, else the
     * Piano Roll pattern's BPM while it is the player's sequence, else the manual "tempo" parameter.
     * "Manual" source: always the "tempo" parameter. Safe from any thread.
     */
    double getEffectiveTempoBpm() const noexcept;
    enum class TempoOrigin { manual, host, pattern };
    TempoOrigin getEffectiveTempoOrigin() const noexcept;
    double getActiveSampleRate() const noexcept { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void setParamValue (const juce::String& paramId, float plainValue);
    nominalgain::dsp::SynthParameters readParametersFromAtomics() const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    nominalgain::plugin::MidiFilePlayer midiFilePlayer;
    nominalgain::dsp::SynthEngine synthEngine;
    nominalgain::plugin::NogSequence nogSequence;
    juce::String nogName { "Untitled.nog" };
    std::atomic<std::uint64_t> nogPlayerVersion { 0 };
    std::atomic<double> nogBpm { nominalgain::plugin::NogSequence::kDefaultBpm };
    std::atomic<double> lastHostBpm { 0.0 }; // 0 = host reports no tempo (e.g. standalone)
    int currentProgramIndex { 0 };

    std::atomic<float>* waveformParam { nullptr };
    std::atomic<float>* filterTypeParam { nullptr };
    std::atomic<float>* cutoffParam { nullptr };
    std::atomic<float>* resonanceParam { nullptr };
    std::atomic<float>* filterEnvAmountParam { nullptr };
    std::atomic<float>* velocityToFilterParam { nullptr };
    std::atomic<float>* driveParam { nullptr };
    std::atomic<float>* filterAttackParam { nullptr };
    std::atomic<float>* filterDecayParam { nullptr };
    std::atomic<float>* filterSustainParam { nullptr };
    std::atomic<float>* filterReleaseParam { nullptr };
    std::atomic<float>* ampAttackParam { nullptr };
    std::atomic<float>* ampDecayParam { nullptr };
    std::atomic<float>* ampSustainParam { nullptr };
    std::atomic<float>* ampReleaseParam { nullptr };
    std::atomic<float>* reverbEnabledParam { nullptr };
    std::atomic<float>* reverbMixParam { nullptr };
    std::atomic<float>* reverbSizeParam { nullptr };
    std::atomic<float>* outputGainParam { nullptr };
    std::atomic<float>* unisonVoicesParam { nullptr };
    std::atomic<float>* unisonDetuneParam { nullptr };
    std::atomic<float>* stereoSpreadParam { nullptr };
    std::atomic<float>* midLayerMixParam { nullptr };
    std::atomic<float>* pitchEnvAmountParam { nullptr };
    std::atomic<float>* pitchEnvDecayParam { nullptr };
    std::atomic<float>* lfoRateParam { nullptr };
    std::atomic<float>* lfoToPitchParam { nullptr };
    std::atomic<float>* lfoToFilterParam { nullptr };
    std::atomic<float>* reverbLowCutParam { nullptr };
    std::atomic<float>* delayEnabledParam { nullptr };
    std::atomic<float>* delayDivisionParam { nullptr };
    std::atomic<float>* delayFeedbackParam { nullptr };
    std::atomic<float>* delayMixParam { nullptr };
    std::atomic<float>* sidechainEnabledParam { nullptr };
    std::atomic<float>* sidechainDepthParam { nullptr };
    std::atomic<float>* tempoParam { nullptr };
    std::atomic<float>* tempoSourceParam { nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NominalGainAudioProcessor)
};
