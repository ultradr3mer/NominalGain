#pragma once

#include <array>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Ladder24Filter.h"
#include "dsp/PolyBlepOscillator.h"
#include "dsp/SynthParameters.h"

namespace nominalgain::dsp
{

/** Per-sub-block modulation the engine hands to every voice (no allocation, plain values). */
struct VoiceModulation
{
    float lfoValue { 0.0f };             // shared sine LFO, [-1, 1], for this sub-block
    float lfoToPitchCents { 0.0f };      // peak pitch wobble in cents
    float lfoToFilterOct { 0.0f };       // peak cutoff wobble in octaves
    float pitchEnvSemitones { 0.0f };    // pitch-envelope depth at its start value (1.0)
    float pitchEnvDecayFactor { 1.0f };  // multiplier for the pitch-envelope level after this sub-block
};

/**
 * Single polyphonic synth voice, rendered in stereo:
 * unison stack of 1..7 PolyBLEP oscillators (detuned + panned, 1/sqrt(N) gain)
 * + optional square octave-up mid layer -> stereo resonant LPF (modulated by Filter ADSR) -> Drive -> Amp ADSR.
 * Pitch envelope + LFO -> pitch retune all oscillators per sub-block; LFO -> filter offsets the cutoff.
 * With 1 unison voice and no spread, L and R are identical (the plain single saw).
 */
class Voice
{
public:
    static constexpr int maxUnisonVoices = 7;
    static constexpr float maxDetuneCents = 50.0f;

    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;

    void noteOn (int newMidiNote, float newVelocity, std::uint64_t newStartOrder,
                 const SynthParameters& params) noexcept;
    void noteOff() noexcept;

    void renderAndAdd (juce::AudioBuffer<float>& outputBuffer,
                       int startSample,
                       int numSamples,
                       const SynthParameters& params,
                       float baseCutoffHz,
                       float resonanceNorm,
                       float filterEnvOctaves,
                       float unisonDetune,
                       float stereoSpread,
                       float drive,
                       const VoiceModulation& modulation) noexcept;

    bool isActive() const noexcept { return active; }
    bool isReleasing() const noexcept { return active && releasing; }
    int getMidiNote() const noexcept { return midiNote; }
    std::uint64_t getStartOrder() const noexcept { return startOrder; }
    float getLastOutputLeft() const noexcept { return lastOutputLeft; }
    float getLastOutputRight() const noexcept { return lastOutputRight; }

private:
    void updateAdsrParameters (const SynthParameters& params) noexcept;
    void applyFilterParameters (FilterType filterType, float cutoffHz, float resonanceNorm) noexcept;
    void updateUnisonLayout (int numVoices, float detune, float spread, float midMix) noexcept;
    void applyOscillatorFrequencies (double pitchMultiplier) noexcept;
    static float midiNoteToHz (int noteNumber) noexcept;

    double sampleRate { 48000.0 };
    int maximumBlockSize { 512 };

    std::array<PolyBlepOscillator, maxUnisonVoices> oscillators;
    std::array<float, maxUnisonVoices> unisonGainLeft {};
    std::array<float, maxUnisonVoices> unisonGainRight {};
    PolyBlepOscillator midLayerOscillator;
    std::array<double, maxUnisonVoices> unisonRatio {}; // detune ratio of each unison oscillator
    double noteHz { 440.0 };
    double appliedPitchMultiplier { 1.0 };
    bool frequenciesDirty { true };
    float pitchEnvLevel { 0.0f };       // 1 at note-on, decays exponentially to 0
    int unisonCount { 1 };
    float layoutDetune { -1.0f };
    float layoutSpread { -1.0f };
    float midLayerGain { 0.0f };

    Ladder24Filter ladderLeft;
    Ladder24Filter ladderRight;
    juce::dsp::StateVariableTPTFilter<float> svfFilter; // 2 channels
    juce::ADSR filterEnv;
    juce::ADSR ampEnv;

    juce::AudioBuffer<float> stereoBuffer;

    bool active { false };
    bool releasing { false };
    int midiNote { -1 };
    float velocity { 0.0f };
    std::uint64_t startOrder { 0 };
    float lastOutputLeft { 0.0f };
    float lastOutputRight { 0.0f };

    // Click-free fade-out tail when a busy voice is stolen.
    float stealTailLeft { 0.0f };
    float stealTailRight { 0.0f };
    int stealTailSamplesRemaining { 0 };
    int stealTailTotalSamples { 96 };

    float lastAmpAttackMs { -1.0f };
    float lastAmpDecayMs { -1.0f };
    float lastAmpSustain { -1.0f };
    float lastAmpReleaseMs { -1.0f };

    float lastFilterAttackMs { -1.0f };
    float lastFilterDecayMs { -1.0f };
    float lastFilterSustain { -1.0f };
    float lastFilterReleaseMs { -1.0f };
};

} // namespace nominalgain::dsp
