#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace nominalgain::dsp
{

/**
 * Zero-delay-feedback 4-pole (24 dB/oct) ladder low-pass filter.
 * Tracks fast envelope modulation without hidden multi-millisecond cutoff lag.
 */
class Ladder24Filter
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        reset();
    }

    void reset() noexcept
    {
        z.fill (0.0f);
    }

    void setCutoffFrequencyHz (float newCutoffHz) noexcept
    {
        cutoffHz = std::clamp (newCutoffHz, 20.0f, static_cast<float> (sampleRate * 0.45));
        const double wd = 2.0 * 3.14159265358979323846 * static_cast<double> (cutoffHz);
        const double T = 1.0 / sampleRate;
        const double g = std::tan (wd * T * 0.5);
        G = static_cast<float> (g / (1.0 + g));
    }

    void setResonance (float normalizedResonance) noexcept
    {
        const float clamped = std::clamp (normalizedResonance, 0.0f, 0.95f);
        k = clamped * 3.6f; // stays below self-oscillation (k = 4.0)
    }

    float processSample (float input) noexcept
    {
        const float g = G;
        const float oneMinusG = 1.0f - g;

        const float s0 = oneMinusG * z[0];
        const float s1 = oneMinusG * z[1];
        const float s2 = oneMinusG * z[2];
        const float s3 = oneMinusG * z[3];

        const float g2 = g * g;
        const float g3 = g2 * g;
        const float g4 = g2 * g2;

        const float S = g3 * s0 + g2 * s1 + g * s2 + s3;
        const float compensatedInput = input * (1.0f + 0.5f * k);
        float u = (compensatedInput - k * S) / (1.0f + k * g4);

        if (k > 0.01f)
            u = std::tanh (u);

        float signal = u;
        for (size_t stage = 0; stage < 4; ++stage)
        {
            const float v = g * (signal - z[stage]);
            const float y = v + z[stage];
            z[stage] = y + v;
            signal = y;
        }

        return signal;
    }

private:
    double sampleRate { 48000.0 };
    float cutoffHz { 1000.0f };
    float G { 0.05f };
    float k { 0.0f };
    std::array<float, 4> z {};
};

} // namespace nominalgain::dsp
