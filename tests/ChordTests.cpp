#include <algorithm>

#include <juce_core/juce_core.h>

#include "plugin/Chords.h"

namespace
{

using nominalgain::plugin::ChordType;
using nominalgain::plugin::kProgressionPads;
using nominalgain::plugin::makeChord;
using nominalgain::plugin::NoteRefCounter;

class ChordTests final : public juce::UnitTest
{
public:
    ChordTests() : juce::UnitTest ("NominalGain Chord Tests") {}

    void runTest() override
    {
        beginTest ("Triads and single notes");
        {
            const auto cMajor = makeChord (60, ChordType::major);
            expectEquals (cMajor.count, 3);
            expectEquals (cMajor.notes[0], 60);
            expectEquals (cMajor.notes[1], 64);
            expectEquals (cMajor.notes[2], 67);

            const auto aMinor = makeChord (57, ChordType::minor);
            expectEquals (aMinor.count, 3);
            expectEquals (aMinor.notes[1], 60);
            expectEquals (aMinor.notes[2], 64);

            const auto single = makeChord (61, ChordType::single);
            expectEquals (single.count, 1);
            expectEquals (single.notes[0], 61);
            expect (! single.contains (65));
        }

        beginTest ("Notes above 127 are left out");
        {
            const auto top = makeChord (124, ChordType::major);
            expectEquals (top.count, 1);
            expectEquals (top.notes[0], 124);
        }

        beginTest ("Progression pads are Gm - F - Dm - Eb in G minor");
        {
            expectEquals (juce::String (kProgressionPads[0].name), juce::String ("Gm"));
            expectEquals (juce::String (kProgressionPads[3].name), juce::String ("Eb"));

            // Every pad note must be in G natural minor: G A Bb C D Eb F.
            const std::array<int, 7> gMinorPitchClasses { 7, 9, 10, 0, 2, 3, 5 };
            for (const auto& pad : kProgressionPads)
            {
                const auto chord = makeChord (pad.root, pad.type);
                expectEquals (chord.count, 3);
                for (int i = 0; i < chord.count; ++i)
                {
                    const int pc = chord.notes[(size_t) i] % 12;
                    expect (std::find (gMinorPitchClasses.begin(), gMinorPitchClasses.end(), pc)
                                != gMinorPitchClasses.end(),
                            juce::String (pad.name) + " contains a note outside G minor");
                    // Inside the on-screen keyboard range C2..C7.
                    expect (chord.notes[(size_t) i] >= 36 && chord.notes[(size_t) i] <= 96);
                }
            }

            expectEquals (makeChord (kProgressionPads[0].root, kProgressionPads[0].type).notes[1], 58); // Bb3
            expectEquals (makeChord (kProgressionPads[1].root, kProgressionPads[1].type).notes[1], 57); // A3
        }

        beginTest ("Shared notes stay on until the last chord releases them");
        {
            NoteRefCounter counter;
            expect (counter.press (64));   // C major's E
            expect (! counter.press (64)); // E minor's E: already sounding
            expect (! counter.release (64));
            expectEquals (counter.getCount (64), 1);
            expect (counter.release (64));
            expect (! counter.release (64)); // extra release is ignored
            expect (! counter.press (128));
        }
    }
};

ChordTests chordTests;

} // namespace
