#include "plugin/MidiFilePlayer.h"
#include "plugin/NogSequence.h"
#include "plugin/OfflineWavRenderer.h"

#include <algorithm>
#include <cmath>

namespace nominalgain::plugin
{

bool MidiFilePlayer::loadFromFile (const juce::File& file)
{
    std::vector<MidiEvent> events;
    double endSeconds = 0.0;
    if (! OfflineWavRenderer::loadMidiEventsFromFile (file, events, endSeconds, true))
        return false;

    setSequenceEvents (std::move (events), endSeconds + 0.25, file.getFileName(), false);
    return true;
}

std::uint64_t MidiFilePlayer::setSequenceEvents (std::vector<MidiEvent> events,
                                                 double durationSeconds,
                                                 const juce::String& name,
                                                 bool keepPlayhead)
{
    std::stable_sort (events.begin(), events.end(),
                      [] (const MidiEvent& a, const MidiEvent& b) { return a.timeSeconds < b.timeSeconds; });

    auto data = std::make_shared<SequenceData>();
    data->version = nextVersion++;
    data->fileName = name;
    data->keepPlayhead = keepPlayhead;
    data->durationSeconds = std::max (0.1, durationSeconds);
    data->events = std::move (events);

    uiDurationSeconds = data->durationSeconds;
    uiFileName = data->fileName;

    uiOwnedSequences.push_back (data);
    activeSequence.store (data.get(), std::memory_order_release);
    if (! keepPlayhead)
    {
        rewindRequested.store (true, std::memory_order_release);
        displayPositionSeconds.store (0.0, std::memory_order_relaxed);
    }

    pruneRetiredSequences();
    return data->version;
}

std::uint64_t MidiFilePlayer::loadFromNog (const NogSequence& sequence, const juce::String& name, bool keepPlayhead)
{
    double durationSeconds = 0.0;
    auto events = sequence.toTimedMidiEvents (&durationSeconds);
    return setSequenceEvents (std::move (events), durationSeconds, name, keepPlayhead);
}

std::uint64_t MidiFilePlayer::getActiveSequenceVersion() const noexcept
{
    const auto* current = activeSequence.load (std::memory_order_acquire);
    return current != nullptr ? current->version : 0;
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
    if (hasPlayableSequence())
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

std::shared_ptr<const MidiFilePlayer::SequenceData> MidiFilePlayer::getActiveSequenceSnapshot() const noexcept
{
    const auto* current = activeSequence.load (std::memory_order_acquire);
    if (current == nullptr)
        return {};

    for (auto it = uiOwnedSequences.rbegin(); it != uiOwnedSequences.rend(); ++it)
    {
        if (it->get() == current)
            return *it;
    }
    return {};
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

void MidiFilePlayer::seekTo (const SequenceData& seq, double seconds) noexcept
{
    playheadSeconds = (seconds >= 0.0 && seconds < seq.durationSeconds) ? seconds : 0.0;

    // Events exactly at the playhead have not been emitted yet (the window is [playhead, end)).
    const auto it = std::lower_bound (seq.events.begin(), seq.events.end(), playheadSeconds,
                                      [] (const MidiEvent& e, double t) { return e.timeSeconds < t; });
    nextEventIndex = static_cast<size_t> (std::distance (seq.events.begin(), it));
}

void MidiFilePlayer::fillMidiBuffer (juce::MidiBuffer& midiMessages, int numSamples) noexcept
{
    if (numSamples <= 0 || sampleRate <= 0.0)
        return;

    const SequenceData* seq = activeSequence.load (std::memory_order_acquire);
    if (seq != nullptr)
        audioAckVersion.store (seq->version, std::memory_order_release);

    const bool isNowPlaying = playing.load (std::memory_order_acquire) && seq != nullptr && ! seq->events.empty();

    const bool rewind = rewindRequested.exchange (false, std::memory_order_acq_rel);
    const bool sequenceChanged = seq != nullptr && seq->version != lastAudioSequenceVersion;

    if (rewind || sequenceChanged)
    {
        if (wasPlaying)
            releaseSoundingNotes (midiMessages, 0);

        if (sequenceChanged && ! rewind && seq->keepPlayhead)
        {
            seekTo (*seq, playheadSeconds);
        }
        else
        {
            playheadSeconds = 0.0;
            nextEventIndex = 0;
        }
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
