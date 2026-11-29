#pragma once

#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Ladder24Filter.h"
#include "dsp/PolyBlepOscillator.h"
#include "dsp/SynthParameters.h"

namespace nominalgain::dsp
{

/**
 * Single polyphonic synth voice:
 * PolyBLEP oscillator -> resonant LPF (modulated by Filter ADSR) -> Amp ADSR.
 */
class Voice
{
public:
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
                       float filterEnvOctaves) noexcept;

    bool isActive() const noexcept { return active; }
    bool isReleasing() const noexcept { return active && releasing; }
    int getMidiNote() const noexcept { return midiNote; }
    std::uint64_t getStartOrder() const noexcept { return startOrder; }
    float getLastOutput() const noexcept { return lastOutputSample; }

private:
    void updateAdsrParameters (const SynthParameters& params) noexcept;
    void applyFilterParameters (FilterType filterType, float cutoffHz, float resonanceNorm) noexcept;
    static float midiNoteToHz (int noteNumber) noexcept;

    double sampleRate { 48000.0 };
    int maximumBlockSize { 512 };

    PolyBlepOscillator oscillator;
    Ladder24Filter ladderFilter;
    juce::dsp::StateVariableTPTFilter<float> svfFilter;
    juce::ADSR filterEnv;
    juce::ADSR ampEnv;

    juce::AudioBuffer<float> monoBuffer;

    bool active { false };
    bool releasing { false };
    int midiNote { -1 };
    float velocity { 0.0f };
    std::uint64_t startOrder { 0 };
    float lastOutputSample { 0.0f };

    // Click-free fade-out tail when a busy voice is stolen.
    float stealTailSample { 0.0f };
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
