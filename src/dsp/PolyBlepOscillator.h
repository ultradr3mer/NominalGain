#pragma once

#include <cmath>
#include "dsp/SynthParameters.h"

namespace nominalgain::dsp
{

/**
 * Anti-aliased PolyBLEP oscillator supporting saw and 50%-duty square waves.
 */
class PolyBlepOscillator
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        updateIncrement();
    }

    void reset (double initialPhase = 0.0) noexcept
    {
        phase = initialPhase - std::floor (initialPhase);
    }

    void setFrequency (double newFrequencyHz) noexcept
    {
        frequencyHz = newFrequencyHz > 0.0 ? newFrequencyHz : 440.0;
        updateIncrement();
    }

    void setWaveform (Waveform newWaveform) noexcept
    {
        waveform = newWaveform;
    }

    float nextSample() noexcept
    {
        const double dt = phaseIncrement;
        double sample = 0.0;

        if (waveform == Waveform::saw)
        {
            sample = 2.0 * phase - 1.0;
            sample -= polyBlep (phase, dt);
        }
        else
        {
            sample = (phase < 0.5) ? 1.0 : -1.0;
            sample += polyBlep (phase, dt);
            const double shifted = phase + 0.5;
            const double wrapped = shifted >= 1.0 ? shifted - 1.0 : shifted;
            sample -= polyBlep (wrapped, dt);
        }

        phase += dt;
        if (phase >= 1.0)
            phase -= 1.0;

        return static_cast<float> (sample);
    }

private:
    static double polyBlep (double t, double dt) noexcept
    {
        if (dt <= 0.0)
            return 0.0;

        if (t < dt)
        {
            const double x = t / dt;
            return x + x - x * x - 1.0;
        }

        if (t > 1.0 - dt)
        {
            const double x = (t - 1.0) / dt;
            return x * x + x + x + 1.0;
        }

        return 0.0;
    }

    void updateIncrement() noexcept
    {
        phaseIncrement = frequencyHz / sampleRate;
        if (phaseIncrement >= 0.5)
            phaseIncrement = 0.499;
    }

    double sampleRate { 48000.0 };
    double frequencyHz { 440.0 };
    double phase { 0.0 };
    double phaseIncrement { 440.0 / 48000.0 };
    Waveform waveform { Waveform::saw };
};

} // namespace nominalgain::dsp
