#pragma once

#include <optional>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "dsp/SequenceRenderer.h"
#include "dsp/SynthParameters.h"

namespace nominalgain::plugin
{

/** One note of a `.nog` pattern, in musical time (quarter-note beats). */
struct NogNote
{
    int pitch { 60 };              // MIDI note 0..127
    double startBeat { 0.0 };
    double durationBeats { 1.0 };
    double velocity { 0.8 };       // 0..1

    double getEndBeat() const noexcept { return startBeat + durationBeats; }
};

/**
 * NominalGain pattern/project (`.nog`, JSON):
 *
 *   {
 *     "version": 1, "bpm": 140.0, "timeSigNum": 4, "timeSigDen": 4, "lengthBeats": 16.0,
 *     "notes": [ { "pitch": 67, "startBeat": 0.0, "durationBeats": 0.5, "velocity": 0.85 }, ... ],
 *     "synthParameters": { "waveform": "saw", "cutoff": 850.0, ... }   // optional
 *   }
 *
 * Beats are quarter notes. `synthParameters` keys match the APVTS parameter IDs.
 * The pattern loops over `lengthBeats`; notes past that point are kept but not played.
 */
class NogSequence
{
public:
    static constexpr int kFormatVersion = 1;
    static constexpr double kDefaultBpm = 140.0;
    static constexpr double kDefaultLengthBeats = 16.0;
    static constexpr double kMinBpm = 20.0;
    static constexpr double kMaxBpm = 400.0;
    static constexpr double kMinDurationBeats = 1.0 / 64.0;
    static constexpr double kMaxLengthBeats = 4096.0;

    int version { kFormatVersion };
    double bpm { kDefaultBpm };
    int timeSigNum { 4 };
    int timeSigDen { 4 };
    double lengthBeats { kDefaultLengthBeats };
    std::vector<NogNote> notes;
    std::optional<nominalgain::dsp::SynthParameters> synthParameters;

    // Musical-time helpers
    double getSecondsPerBeat() const noexcept { return 60.0 / bpm; }
    double beatsToSeconds (double beats) const noexcept { return beats * getSecondsPerBeat(); }
    double secondsToBeats (double seconds) const noexcept { return seconds / getSecondsPerBeat(); }
    double getBeatsPerBar() const noexcept;
    double getDurationSeconds() const noexcept { return beatsToSeconds (lengthBeats); }
    double getLastNoteEndBeat() const noexcept;

    /** Clamps every field into its valid range (bpm, pitch, velocity, durations, ...). */
    void sanitise();

    /**
     * Converts the pattern into time-sorted note-on/off events on MIDI channel 1.
     * - Notes are clipped to `lengthBeats`; notes starting at or after it are skipped.
     * - Overlapping notes of the same pitch are shortened so each note-off belongs to its own note-on.
     * - At equal timestamps note-offs come before note-ons, so a note ending exactly where a
     *   same-pitch note starts re-triggers cleanly.
     */
    std::vector<nominalgain::dsp::TimedMidiEvent> toTimedMidiEvents (double* durationSecondsOut = nullptr) const;

    // JSON
    juce::var toVar() const;
    juce::String toJsonString() const;
    static std::optional<NogSequence> fromVar (const juce::var& json, juce::String* errorOut = nullptr);
    static std::optional<NogSequence> fromJsonString (const juce::String& text, juce::String* errorOut = nullptr);

    bool saveToFile (const juce::File& file, juce::String* errorOut = nullptr) const;
    static std::optional<NogSequence> loadFromFile (const juce::File& file, juce::String* errorOut = nullptr);

    /**
     * Imports the notes of a `.mid` file (GM channel 10 drums skipped, like OfflineWavRenderer).
     * Event times in seconds are converted to beats at `bpm`, so playback at that tempo keeps the
     * file's timing. Pass `bpm <= 0` to use the file's first tempo event (120 BPM if none).
     */
    static std::optional<NogSequence> fromMidiFile (const juce::File& midiFile,
                                                    double bpm,
                                                    juce::String* errorOut = nullptr);

    // synthParameters <-> JSON (keys = APVTS parameter IDs)
    static juce::var synthParametersToVar (const nominalgain::dsp::SynthParameters& params);
    static nominalgain::dsp::SynthParameters synthParametersFromVar (const juce::var& json);
};

} // namespace nominalgain::plugin
