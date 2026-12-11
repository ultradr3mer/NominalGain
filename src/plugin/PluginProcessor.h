#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/SynthEngine.h"
#include "plugin/MidiFilePlayer.h"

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

    void applyPreset (int index);

    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts; }
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }
    nominalgain::plugin::MidiFilePlayer& getMidiFilePlayer() noexcept { return midiFilePlayer; }
    nominalgain::dsp::SynthParameters getParametersSnapshot() const noexcept { return readParametersFromAtomics(); }
    double getActiveSampleRate() const noexcept { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void setParamValue (const juce::String& paramId, float plainValue);
    nominalgain::dsp::SynthParameters readParametersFromAtomics() const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    nominalgain::plugin::MidiFilePlayer midiFilePlayer;
    nominalgain::dsp::SynthEngine synthEngine;
    int currentProgramIndex { 0 };

    std::atomic<float>* waveformParam { nullptr };
    std::atomic<float>* filterTypeParam { nullptr };
    std::atomic<float>* cutoffParam { nullptr };
    std::atomic<float>* resonanceParam { nullptr };
    std::atomic<float>* filterEnvAmountParam { nullptr };
    std::atomic<float>* velocityToFilterParam { nullptr };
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NominalGainAudioProcessor)
};
