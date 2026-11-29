#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace nominalgain::dsp
{

/**
 * Pure DSP synthesizer engine, independent of GUI and plugin wrappers.
 */
class SynthEngine
{
public:
    void prepare (double newSampleRate, int maxBlockSize);
    void reset() noexcept;
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept;

private:
    double sampleRate { 48000.0 };
    int maximumBlockSize { 512 };
};

} // namespace nominalgain::dsp
