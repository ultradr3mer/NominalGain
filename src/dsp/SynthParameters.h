#pragma once

namespace nominalgain::dsp
{

enum class Waveform : int
{
    saw = 0,
    square = 1
};

enum class FilterType : int
{
    ladder = 0,
    svf = 1
};

/**
 * Plain POD parameter snapshot passed from host/APVTS into SynthEngine.
 * Keeps pure DSP independent of AudioProcessorValueTreeState and GUI headers.
 * Defaults correspond to the "Reference Pluck" factory preset (PROJECT.md §3–4).
 */
struct SynthParameters
{
    Waveform waveform { Waveform::saw };
    FilterType filterType { FilterType::ladder };

    float cutoffHz { 850.0f };
    float resonance { 0.22f };          // normalized [0, 0.95]
    float filterEnvOctaves { 3.5f };    // signed octaves [-4, +6]
    float velocityToFilter { 0.35f };   // [0, 1]

    float filterAttackMs { 1.5f };
    float filterDecayMs { 165.0f };
    float filterSustain { 0.08f };
    float filterReleaseMs { 90.0f };

    float ampAttackMs { 1.5f };
    float ampDecayMs { 240.0f };
    float ampSustain { 0.05f };
    float ampReleaseMs { 85.0f };

    bool reverbEnabled { false };       // off by default: keeps the M2 sound and old saved states unchanged
    float reverbMix { 0.22f };          // [0, 1]
    float reverbSize { 0.55f };         // [0, 1]

    float outputGainDb { -4.0f };

    static constexpr SynthParameters referencePluck() noexcept
    {
        return {};
    }

    static constexpr SynthParameters openSaw() noexcept
    {
        SynthParameters p;
        p.cutoffHz = 20000.0f;
        p.resonance = 0.0f;
        p.filterEnvOctaves = 0.0f;
        p.velocityToFilter = 0.0f;
        p.ampAttackMs = 2.0f;
        p.ampDecayMs = 50.0f;
        p.ampSustain = 1.0f;
        p.ampReleaseMs = 50.0f;
        p.reverbEnabled = false;
        p.reverbMix = 0.0f;
        p.outputGainDb = -6.0f;
        return p;
    }
};

} // namespace nominalgain::dsp
