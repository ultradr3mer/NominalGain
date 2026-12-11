#pragma once

#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "dsp/SequenceRenderer.h"
#include "dsp/SynthParameters.h"

namespace nominalgain::plugin
{

/**
 * Shared MIDI-file loader and 24-bit WAV exporter used by both the
 * standalone/plugin UI ("Render WAV...") and the NominalGainRender CLI.
 */
class OfflineWavRenderer
{
public:
    static constexpr int kDrumChannel = 10;

    static bool loadMidiEventsFromFile (const juce::File& midiFile,
                                        std::vector<nominalgain::dsp::TimedMidiEvent>& eventsOut,
                                        double& sequenceEndSecondsOut,
                                        bool skipDrumChannel = true,
                                        juce::String* errorOut = nullptr);

    static bool writeBufferToWavFile (const juce::AudioBuffer<float>& buffer,
                                      double sampleRate,
                                      const juce::File& outFile,
                                      juce::String* errorOut = nullptr);

    static bool renderEventsToWavFile (const std::vector<nominalgain::dsp::TimedMidiEvent>& events,
                                       double sequenceEndSeconds,
                                       double tailSeconds,
                                       double sampleRate,
                                       const nominalgain::dsp::SynthParameters& params,
                                       const juce::File& outFile,
                                       int* renderedSamplesOut = nullptr,
                                       double* renderedDurationOut = nullptr,
                                       juce::String* errorOut = nullptr);
};

} // namespace nominalgain::plugin
