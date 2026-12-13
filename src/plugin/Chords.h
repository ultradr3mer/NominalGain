#pragma once

#include <array>
#include <cstddef>

// Chord helpers for the testbench (chord buttons + progression pads).
// Pure logic: no JUCE, no GUI, so it can be unit tested and reused anywhere.

namespace nominalgain::plugin
{

enum class ChordType
{
    single, // just the clicked note
    major,  // root, +4, +7
    minor   // root, +3, +7
};

struct ChordNotes
{
    std::array<int, 3> notes { -1, -1, -1 };
    int count { 0 };

    bool contains (int note) const noexcept
    {
        for (int i = 0; i < count; ++i)
            if (notes[(size_t) i] == note)
                return true;
        return false;
    }
};

// Root-position triad on `root`. Notes outside 0..127 are left out.
constexpr ChordNotes makeChord (int root, ChordType type) noexcept
{
    ChordNotes chord;
    const int third = type == ChordType::minor ? 3 : 4;
    const std::array<int, 3> offsets { 0, third, 7 };
    const int numNotes = type == ChordType::single ? 1 : 3;

    for (int i = 0; i < numNotes; ++i)
    {
        const int note = root + offsets[(size_t) i];
        if (note >= 0 && note <= 127)
            chord.notes[(size_t) chord.count++] = note;
    }
    return chord;
}

struct ProgressionPad
{
    const char* name;
    int root; // MIDI note, root position voicing from here
    ChordType type;
};

// The reference progression (PROJECT.md §3.1): Gm – F – Dm – E♭, roots in octave 3.
inline constexpr std::array<ProgressionPad, 4> kProgressionPads { {
    { "Gm", 55, ChordType::minor },  // G3 Bb3 D4
    { "F", 53, ChordType::major },   // F3 A3 C4
    { "Dm", 50, ChordType::minor },  // D3 F3 A3
    { "Eb", 51, ChordType::major },  // Eb3 G3 Bb3
} };

// Counts how many held chords use each note, so that two overlapping chords
// sharing a note don't cut it off when only one of them is released.
class NoteRefCounter
{
public:
    // Returns true if the note just became active (send note-on).
    bool press (int note) noexcept
    {
        if (note < 0 || note > 127)
            return false;
        return counts[(size_t) note]++ == 0;
    }

    // Returns true if the note just became inactive (send note-off).
    bool release (int note) noexcept
    {
        if (note < 0 || note > 127 || counts[(size_t) note] == 0)
            return false;
        return --counts[(size_t) note] == 0;
    }

    int getCount (int note) const noexcept
    {
        return (note < 0 || note > 127) ? 0 : counts[(size_t) note];
    }

private:
    std::array<int, 128> counts {};
};

} // namespace nominalgain::plugin
