#include "dsp/SynthEngine.h"

namespace nominalgain::dsp
{

void SynthEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    maximumBlockSize = maxBlockSize > 0 ? maxBlockSize : 512;
    reset();
}

void SynthEngine::reset() noexcept
{
}

void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages) noexcept
{
    juce::ignoreUnused (midiMessages);
    buffer.clear();
}

} // namespace nominalgain::dsp
