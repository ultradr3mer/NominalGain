#pragma once

#include <array>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include "dsp/SynthParameters.h"
#include "dsp/Voice.h"

namespace nominalgain::dsp
{

/**
 * Polyphonic synthesizer engine (8 voices with voice stealing + click-free stereo reverb).
 * Pure DSP: zero GUI or plugin-host dependencies.
 */
class SynthEngine
{
public:
    static constexpr int maxVoices = 8;

    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;

    void setParameters (const SynthParameters& newParameters) noexcept;
    const SynthParameters& getParameters() const noexcept { return parameters; }

    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept;

    int getActiveVoiceCount() const noexcept;

private:
    void handleMidiMessage (const juce::MidiMessage& message) noexcept;
    void triggerNoteOn (int midiNote, float velocity) noexcept;
    void triggerNoteOff (int midiNote) noexcept;
    void allNotesOff() noexcept;
    void updateReverbParameters (float roomSize) noexcept;
    Voice& selectVoiceForNote (int midiNote) noexcept;

    double sampleRate { 48000.0 };
    int maximumBlockSize { 512 };
    std::uint64_t noteSequenceCounter { 0 };

    SynthParameters parameters;
    std::array<Voice, maxVoices> voices;

    juce::Reverb reverb;
    juce::AudioBuffer<float> reverbScratchBuffer;
    float lastReverbSize { -1.0f };
    bool reverbTailSilent { false };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> resonanceSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> filterEnvAmountSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> reverbSendSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> reverbMixSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dryDuckSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmoother;
};

} // namespace nominalgain::dsp
