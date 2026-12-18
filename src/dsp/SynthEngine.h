#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/SynthParameters.h"
#include "dsp/Voice.h"

namespace nominalgain::dsp
{

/**
 * Polyphonic synthesizer engine: 8 stereo voices with voice stealing, followed by the FX bus
 * (per-voice pitch envelope and one shared, free-running sine LFO for pitch / cutoff wobble)
 * tempo-synced ping-pong delay -> click-free stereo reverb (low-cut wet return) -> 4/4 sidechain ducking
 * -> output gain.
 * Pure DSP: zero GUI or plugin-host dependencies. No allocation after prepare().
 */
class SynthEngine
{
public:
    static constexpr int maxVoices = 8;
    static constexpr double maxDelaySeconds = 2.0;

    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;

    void setParameters (const SynthParameters& newParameters) noexcept;
    const SynthParameters& getParameters() const noexcept { return parameters; }

    /**
     * Locks the sidechain beat phase to a transport position in quarter notes (e.g. host PPQ or
     * the pattern playhead) at the start of the next process() call. Without it the engine
     * free-runs from beat 0 at reset() at parameters.tempoBpm.
     */
    void setBeatPosition (double quarterNotes) noexcept;
    double getBeatPhase() const noexcept { return beatPhase; }

    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept;

    int getActiveVoiceCount() const noexcept;

    /** Current delay time in samples for the given parameters (tempo-synced, clamped to the delay line). */
    double computeDelaySamples (const SynthParameters& params) const noexcept;

private:
    void handleMidiMessage (const juce::MidiMessage& message) noexcept;
    void triggerNoteOn (int midiNote, float velocity) noexcept;
    void triggerNoteOff (int midiNote) noexcept;
    void allNotesOff() noexcept;
    void updateReverbParameters (float roomSize) noexcept;
    Voice& selectVoiceForNote (int midiNote) noexcept;

    void processDelay (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    void processReverb (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    void processSidechain (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    float sidechainDuckShape (double phase, double beatSeconds) const noexcept;

    double sampleRate { 48000.0 };
    int maximumBlockSize { 512 };
    std::uint64_t noteSequenceCounter { 0 };

    SynthParameters parameters;
    std::array<Voice, maxVoices> voices;

    // Reverb
    juce::Reverb reverb;
    juce::AudioBuffer<float> reverbScratchBuffer;
    juce::dsp::StateVariableTPTFilter<float> reverbLowCut; // 2-channel high-pass on the wet return
    float lastReverbSize { -1.0f };
    bool reverbTailSilent { false };

    // Ping-pong delay (pre-allocated circular lines)
    std::vector<float> delayLineLeft;
    std::vector<float> delayLineRight;
    int delayLineLength { 0 };
    int delayWriteIndex { 0 };
    float delayDampLeft { 0.0f };
    float delayDampRight { 0.0f };
    float delayDampCoeff { 0.5f };
    int delaySilentSamples { 0 };
    bool delayTailSilent { true };

    // Sidechain
    double beatPhase { 0.0 };          // [0, 1) within the current quarter note
    double pendingBeatPosition { 0.0 };
    bool hasPendingBeatPosition { false };
    float sidechainGain { 1.0f };      // one-pole smoothed gain (kills any phase-jump discontinuity)
    float sidechainGainCoeff { 0.01f };

    // Free-running sine LFO shared by all voices (phase in cycles, [0, 1)).
    double lfoPhase { 0.0 };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> resonanceSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> filterEnvAmountSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> unisonDetuneSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> stereoSpreadSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> pitchEnvAmountSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lfoRateSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lfoToPitchSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lfoToFilterSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> reverbSendSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> reverbMixSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dryDuckSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> reverbLowCutSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delaySendSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delayMixSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delayFeedbackSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delayTimeSmoother; // samples
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> sidechainAmountSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmoother;
};

} // namespace nominalgain::dsp
