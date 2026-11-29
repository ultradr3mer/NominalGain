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
 */
struct SynthParameters
{
    Waveform waveform { Waveform::saw };
    FilterType filterType { FilterType::ladder };

    float cutoffHz { 6000.0f };
    float resonance { 0.15f }; // normalized [0, 0.95]

    float ampAttackMs { 2.0f };
    float ampDecayMs { 260.0f };
    float ampSustain { 0.20f };
    float ampReleaseMs { 80.0f };

    float outputGainDb { -6.0f };
};

} // namespace nominalgain::dsp
