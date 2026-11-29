#include "plugin/MidiFilePlayer.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::plugin
{

bool MidiFilePlayer::loadFromFile (const juce::File& file)
{
    juce::FileInputStream stream (file);
    if (! stream.openedOk())
        return false;

    juce::MidiFile midiFile;
    if (! midiFile.readFrom (stream))
        return false;

    midiFile.convertTimestampTicksToSeconds();

    juce::MidiMessageSequence merged;
    for (int t = 0; t < midiFile.getNumTracks(); ++t)
    {
        if (const auto* track = midiFile.getTrack (t))
            merged.addSequence (*track, 0.0);
    }
    merged.updateMatchedPairs();
    merged.sort();

    auto data = std::make_shared<SequenceData>();
    data->version = nextVersion++;
    data->fileName = file.getFileName();
    data->durationSeconds = std::max (0.1, merged.getEndTime() + 0.25);
    data->events.reserve (static_cast<size_t> (merged.getNumEvents()));

    for (int i = 0; i < merged.getNumEvents(); ++i)
    {
        const auto* holder = merged.getEventPointer (i);
        if (holder == nullptr)
            continue;

        // Only notes reach the engine: it ignores pedal/controllers, and file-level "all notes off"
        // would also cut notes played live. Channel 10 (GM drums) is skipped – it is not a melodic part.
        const auto& msg = holder->message;
        if (msg.isNoteOnOrOff() && msg.getChannel() != kDrumChannel)
            data->events.push_back (MidiEvent { msg.getTimeStamp(), msg });
    }

    uiDurationSeconds = data->durationSeconds;
    uiFileName = data->fileName;

    uiOwnedSequences.push_back (data);
    activeSequence.store (data.get(), std::memory_order_release);
    rewindRequested.store (true, std::memory_order_release);
    displayPositionSeconds.store (0.0, std::memory_order_relaxed);

    pruneRetiredSequences();
    return true;
}

void MidiFilePlayer::pruneRetiredSequences() noexcept
{
    const auto ack = audioAckVersion.load (std::memory_order_acquire);
    const auto* current = activeSequence.load (std::memory_order_acquire);

    uiOwnedSequences.erase (
        std::remove_if (uiOwnedSequences.begin(), uiOwnedSequences.end(),
                        [ack, current] (const std::shared_ptr<const SequenceData>& seq)
                        {
                            return seq.get() != current && seq->version < ack;
                        }),
        uiOwnedSequences.end());
}

void MidiFilePlayer::play() noexcept
{
    if (activeSequence.load (std::memory_order_acquire) != nullptr)
        playing.store (true, std::memory_order_release);
}

void MidiFilePlayer::stop() noexcept
{
    playing.store (false, std::memory_order_release);
    rewindRequested.store (true, std::memory_order_release);
}

void MidiFilePlayer::setLooping (bool shouldLoop) noexcept
{
    looping.store (shouldLoop, std::memory_order_release);
}

juce::String MidiFilePlayer::getLoadedFileName() const
{
    return uiFileName;
}

void MidiFilePlayer::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    reset();
}

void MidiFilePlayer::reset() noexcept
{
    playheadSeconds = 0.0;
    nextEventIndex = 0;
    wasPlaying = false;
    soundingNotes.reset();
    displayPositionSeconds.store (0.0, std::memory_order_relaxed);
}

void MidiFilePlayer::trackSoundingNote (const juce::MidiMessage& message) noexcept
{
    const auto note = static_cast<size_t> (message.getNoteNumber());
    if (message.isNoteOn())
        soundingNotes.set (note);
    else if (message.isNoteOff())
        soundingNotes.reset (note);
}

void MidiFilePlayer::releaseSoundingNotes (juce::MidiBuffer& midiMessages, int samplePosition) noexcept
{
    // Note-offs only for notes this player started, so live keyboard/host notes keep sounding.
    for (size_t note = 0; note < soundingNotes.size(); ++note)
        if (soundingNotes.test (note))
            midiMessages.addEvent (juce::MidiMessage::noteOff (1, static_cast<int> (note)), samplePosition);

    soundingNotes.reset();
}

void MidiFilePlayer::fillMidiBuffer (juce::MidiBuffer& midiMessages, int numSamples) noexcept
{
    if (numSamples <= 0 || sampleRate <= 0.0)
        return;

    const SequenceData* seq = activeSequence.load (std::memory_order_acquire);
    if (seq != nullptr)
        audioAckVersion.store (seq->version, std::memory_order_release);

    const bool isNowPlaying = playing.load (std::memory_order_acquire) && seq != nullptr && ! seq->events.empty();

    if (rewindRequested.exchange (false, std::memory_order_acq_rel)
        || (seq != nullptr && seq->version != lastAudioSequenceVersion))
    {
        if (wasPlaying)
            releaseSoundingNotes (midiMessages, 0);

        playheadSeconds = 0.0;
        nextEventIndex = 0;
        lastAudioSequenceVersion = seq != nullptr ? seq->version : 0;
    }

    if (! isNowPlaying)
    {
        if (wasPlaying)
        {
            releaseSoundingNotes (midiMessages, 0);
            playheadSeconds = 0.0;
            nextEventIndex = 0;
        }
        wasPlaying = false;
        displayPositionSeconds.store (playheadSeconds, std::memory_order_relaxed);
        return;
    }

    wasPlaying = true;
    const bool shouldLoop = looping.load (std::memory_order_acquire);
    const double blockDuration = static_cast<double> (numSamples) / sampleRate;
    const double duration = std::max (0.05, seq->durationSeconds);

    int sampleCursor = 0;
    double remainingSec = blockDuration;

    while (remainingSec > 1.0e-9 && sampleCursor < numSamples)
    {
        const double windowEndSec = std::min (duration, playheadSeconds + remainingSec);

        while (nextEventIndex < seq->events.size())
        {
            const auto& evt = seq->events[nextEventIndex];
            if (evt.timeSeconds >= windowEndSec)
                break;

            if (evt.timeSeconds >= playheadSeconds)
            {
                const int offset = static_cast<int> (std::llround ((evt.timeSeconds - playheadSeconds) * sampleRate));
                const int localSample = juce::jlimit (sampleCursor, numSamples - 1, sampleCursor + offset);
                midiMessages.addEvent (evt.message, localSample);
                trackSoundingNote (evt.message);
            }
            ++nextEventIndex;
        }

        const double consumedSec = windowEndSec - playheadSeconds;
        const int consumedSamples = static_cast<int> (std::llround (consumedSec * sampleRate));
        sampleCursor = std::min (numSamples, sampleCursor + std::max (0, consumedSamples));
        remainingSec = std::max (0.0, remainingSec - consumedSec);
        playheadSeconds = windowEndSec;

        if (playheadSeconds >= duration - 1.0e-9)
        {
            const int endSample = juce::jlimit (0, numSamples - 1, sampleCursor > 0 ? sampleCursor - 1 : 0);
            releaseSoundingNotes (midiMessages, endSample);
            playheadSeconds = 0.0;
            nextEventIndex = 0;

            if (! shouldLoop)
            {
                playing.store (false, std::memory_order_release);
                wasPlaying = false;
                break;
            }
        }
    }

    displayPositionSeconds.store (playheadSeconds, std::memory_order_relaxed);
}

} // namespace nominalgain::plugin
