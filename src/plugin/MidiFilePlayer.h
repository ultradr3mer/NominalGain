#pragma once

#include <atomic>
#include <bitset>
#include <cstdint>
#include <memory>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "dsp/SequenceRenderer.h"

namespace nominalgain::plugin
{

class NogSequence;

/**
 * Lock-free, real-time-safe MIDI file player.
 * UI thread parses .mid files and swaps immutable sequence pointers;
 * audio thread reads the active sequence and emits sample-accurate MidiMessages.
 */
class MidiFilePlayer
{
public:
    using MidiEvent = nominalgain::dsp::TimedMidiEvent;

    struct SequenceData
    {
        std::uint64_t version { 0 };
        double durationSeconds { 0.0 };
        juce::String fileName;
        bool keepPlayhead { false }; // live edit: continue from the current position instead of rewinding
        std::vector<MidiEvent> events;
    };

    MidiFilePlayer() = default;
    ~MidiFilePlayer() = default;

    // UI-thread methods:
    bool loadFromFile (const juce::File& file);

    /**
     * Publishes an already-built event list (sorted by time) as the active sequence.
     * With keepPlayhead the audio thread keeps its position (clamped to the new length) and
     * only releases its own sounding notes, so live Piano Roll edits don't restart playback.
     * Returns the new sequence version.
     */
    std::uint64_t setSequenceEvents (std::vector<MidiEvent> events,
                                     double durationSeconds,
                                     const juce::String& name,
                                     bool keepPlayhead = false);

    /** Converts a `.nog` pattern with NogSequence::toTimedMidiEvents() and publishes it. */
    std::uint64_t loadFromNog (const NogSequence& sequence, const juce::String& name, bool keepPlayhead = false);
    void play() noexcept;
    void stop() noexcept;
    void setLooping (bool shouldLoop) noexcept;

    bool isPlaying() const noexcept { return playing.load (std::memory_order_acquire); }
    bool isLooping() const noexcept { return looping.load (std::memory_order_acquire); }
    bool hasLoadedSequence() const noexcept { return activeSequence.load (std::memory_order_acquire) != nullptr; }
    bool hasPlayableSequence() const noexcept
    {
        const auto* seq = activeSequence.load (std::memory_order_acquire);
        return seq != nullptr && ! seq->events.empty();
    }
    std::shared_ptr<const SequenceData> getActiveSequenceSnapshot() const noexcept;
    juce::String getLoadedFileName() const;
    std::uint64_t getActiveSequenceVersion() const noexcept;
    double getDurationSeconds() const noexcept { return uiDurationSeconds; }
    double getPositionSeconds() const noexcept { return displayPositionSeconds.load (std::memory_order_relaxed); }

    // Audio-thread methods (lock-free, allocation-free):
    void prepare (double newSampleRate) noexcept;
    void reset() noexcept;
    void fillMidiBuffer (juce::MidiBuffer& midiMessages, int numSamples) noexcept;

private:
    void pruneRetiredSequences() noexcept;
    void trackSoundingNote (const juce::MidiMessage& message) noexcept;
    void releaseSoundingNotes (juce::MidiBuffer& midiMessages, int samplePosition) noexcept;
    void seekTo (const SequenceData& seq, double seconds) noexcept;

    std::atomic<const SequenceData*> activeSequence { nullptr };
    std::atomic<std::uint64_t> audioAckVersion { 0 };
    std::atomic<bool> playing { false };
    std::atomic<bool> looping { true };
    std::atomic<bool> rewindRequested { false };
    std::atomic<double> displayPositionSeconds { 0.0 };

    // UI-thread ownership only:
    std::uint64_t nextVersion { 1 };
    double uiDurationSeconds { 0.0 };
    juce::String uiFileName;
    std::vector<std::shared_ptr<const SequenceData>> uiOwnedSequences;

    // Audio-thread state only:
    double sampleRate { 48000.0 };
    double playheadSeconds { 0.0 };
    size_t nextEventIndex { 0 };
    std::uint64_t lastAudioSequenceVersion { 0 };
    bool wasPlaying { false };
    std::bitset<128> soundingNotes;
};

} // namespace nominalgain::plugin
