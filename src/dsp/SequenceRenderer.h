#pragma once

#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "dsp/SynthParameters.h"

namespace nominalgain::dsp
{

struct TimedMidiEvent
{
    double timeSeconds { 0.0 };
    juce::MidiMessage message;
};

/**
 * Pure DSP offline renderer: turns a time-sorted sequence of MIDI events
 * into a stereo audio buffer using SynthEngine.
 */
class SequenceRenderer
{
public:
    static double estimateTailSeconds (const SynthParameters& params) noexcept;

    static void render (const std::vector<TimedMidiEvent>& events,
                        double sequenceEndSeconds,
                        double tailSeconds,
                        double sampleRate,
                        const SynthParameters& params,
                        juce::AudioBuffer<float>& outBuffer);
};

} // namespace nominalgain::dsp
