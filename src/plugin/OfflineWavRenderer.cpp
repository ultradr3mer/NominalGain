#include "plugin/OfflineWavRenderer.h"

#include <algorithm>
#include <juce_audio_formats/juce_audio_formats.h>

namespace nominalgain::plugin
{

bool OfflineWavRenderer::loadMidiEventsFromFile (const juce::File& midiFileObj,
                                                 std::vector<nominalgain::dsp::TimedMidiEvent>& eventsOut,
                                                 double& sequenceEndSecondsOut,
                                                 bool skipDrumChannel,
                                                 juce::String* errorOut)
{
    eventsOut.clear();
    sequenceEndSecondsOut = 0.0;

    juce::FileInputStream stream (midiFileObj);
    if (! stream.openedOk())
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to open MIDI file: " + midiFileObj.getFullPathName();
        return false;
    }

    juce::MidiFile midiFile;
    if (! midiFile.readFrom (stream))
    {
        if (errorOut != nullptr)
            *errorOut = "Invalid MIDI file: " + midiFileObj.getFullPathName();
        return false;
    }

    midiFile.convertTimestampTicksToSeconds();

    juce::MidiMessageSequence merged;
    for (int t = 0; t < midiFile.getNumTracks(); ++t)
    {
        if (const auto* track = midiFile.getTrack (t))
            merged.addSequence (*track, 0.0);
    }
    merged.updateMatchedPairs();
    merged.sort();

    eventsOut.reserve (static_cast<size_t> (merged.getNumEvents()));
    for (int i = 0; i < merged.getNumEvents(); ++i)
    {
        const auto* holder = merged.getEventPointer (i);
        if (holder == nullptr)
            continue;

        const auto& msg = holder->message;
        if (! msg.isNoteOnOrOff())
            continue;
        if (skipDrumChannel && msg.getChannel() == kDrumChannel)
            continue;

        eventsOut.push_back (nominalgain::dsp::TimedMidiEvent { msg.getTimeStamp(), msg });
        sequenceEndSecondsOut = std::max (sequenceEndSecondsOut, msg.getTimeStamp());
    }

    sequenceEndSecondsOut = std::max (sequenceEndSecondsOut, merged.getEndTime());
    return true;
}

bool OfflineWavRenderer::writeBufferToWavFile (const juce::AudioBuffer<float>& buffer,
                                               double sampleRate,
                                               const juce::File& outFile,
                                               juce::String* errorOut)
{
    const auto parent = outFile.getParentDirectory();
    if (! parent.exists() && ! parent.createDirectory())
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to create output directory: " + parent.getFullPathName();
        return false;
    }

    if (outFile.existsAsFile() && ! outFile.deleteFile())
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to overwrite existing WAV file: " + outFile.getFullPathName();
        return false;
    }

    std::unique_ptr<juce::OutputStream> outStream (outFile.createOutputStream());
    auto* fileStreamPtr = dynamic_cast<juce::FileOutputStream*> (outStream.get());
    if (fileStreamPtr == nullptr || ! fileStreamPtr->openedOk())
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to open output WAV for writing: " + outFile.getFullPathName();
        return false;
    }

    juce::WavAudioFormat wavFormat;
    auto writer = wavFormat.createWriterFor (
        outStream,
        juce::AudioFormatWriterOptions()
            .withSampleRate (sampleRate > 0.0 ? sampleRate : 48000.0)
            .withNumChannels (buffer.getNumChannels())
            .withBitsPerSample (24));

    if (writer == nullptr)
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to create 24-bit WAV writer.";
        return false;
    }

    if (! writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()))
    {
        if (errorOut != nullptr)
            *errorOut = "Failed while writing samples to WAV file.";
        return false;
    }

    return true;
}

bool OfflineWavRenderer::renderEventsToWavFile (const std::vector<nominalgain::dsp::TimedMidiEvent>& events,
                                                double sequenceEndSeconds,
                                                double tailSeconds,
                                                double sampleRate,
                                                const nominalgain::dsp::SynthParameters& params,
                                                const juce::File& outFile,
                                                int* renderedSamplesOut,
                                                double* renderedDurationOut,
                                                juce::String* errorOut)
{
    const double safeRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    juce::AudioBuffer<float> output;
    nominalgain::dsp::SequenceRenderer::render (
        events, sequenceEndSeconds, tailSeconds, safeRate, params, output);

    if (renderedSamplesOut != nullptr)
        *renderedSamplesOut = output.getNumSamples();
    if (renderedDurationOut != nullptr)
        *renderedDurationOut = static_cast<double> (output.getNumSamples()) / safeRate;

    return writeBufferToWavFile (output, safeRate, outFile, errorOut);
}

} // namespace nominalgain::plugin
