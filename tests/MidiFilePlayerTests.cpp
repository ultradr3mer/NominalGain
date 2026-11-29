#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "plugin/MidiFilePlayer.h"

namespace
{

using nominalgain::plugin::MidiFilePlayer;

constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 256;

struct EmittedEvent
{
    juce::int64 absoluteSample;
    juce::MidiMessage message;
};

// Writes a type-1 MIDI file (960 PPQ, default 120 BPM) with the given messages; timestamps in ticks.
juce::File writeMidiFile (const juce::File& dir, const juce::String& name,
                          const std::vector<juce::MidiMessage>& messages)
{
    juce::MidiMessageSequence track;
    for (const auto& m : messages)
        track.addEvent (m);
    track.updateMatchedPairs();

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote (960);
    midiFile.addTrack (track);

    auto file = dir.getChildFile (name);
    file.deleteFile();
    juce::FileOutputStream out (file);
    midiFile.writeTo (out);
    out.flush();
    return file;
}

juce::MidiMessage at (juce::MidiMessage m, double ticks)
{
    m.setTimeStamp (ticks);
    return m;
}

// At 120 BPM / 960 PPQ one tick is 1/1920 s, i.e. 25 samples at 48 kHz.
constexpr double kSamplesPerTick = kSampleRate / 1920.0;

std::vector<EmittedEvent> runBlocks (MidiFilePlayer& player, int numBlocks, juce::int64& sampleClock,
                                     const juce::MidiBuffer* liveInput = nullptr)
{
    std::vector<EmittedEvent> events;
    juce::MidiBuffer buffer;
    for (int b = 0; b < numBlocks; ++b)
    {
        buffer.clear();
        if (liveInput != nullptr && b == 0)
            buffer.addEvents (*liveInput, 0, kBlockSize, 0);

        player.fillMidiBuffer (buffer, kBlockSize);
        for (const auto meta : buffer)
            events.push_back ({ sampleClock + meta.samplePosition, meta.getMessage() });
        sampleClock += kBlockSize;
    }
    return events;
}

class MidiFilePlayerTests final : public juce::UnitTest
{
public:
    MidiFilePlayerTests() : juce::UnitTest ("NominalGain MidiFilePlayer Tests") {}

    void runTest() override
    {
        tempDir = juce::File::createTempFile ("nominalgain-midi-tests");
        tempDir.createDirectory();

        testSampleAccurateTiming();
        testDrumChannelSkipped();
        testOneShotStopsAtEnd();
        testLoopRestarts();
        testStopReleasesOnlyPlayerNotes();

        tempDir.deleteRecursively();
    }

private:
    juce::File tempDir;

    void testSampleAccurateTiming()
    {
        beginTest ("Events land on the right sample across block boundaries");

        // Note on at tick 400 = sample 10000 (block 39, offset 16); off at tick 960 = sample 24000.
        const auto file = writeMidiFile (tempDir, "timing.mid",
                                         { at (juce::MidiMessage::noteOn (1, 60, 0.8f), 400),
                                           at (juce::MidiMessage::noteOff (1, 60), 960) });

        MidiFilePlayer player;
        player.prepare (kSampleRate);
        expect (player.loadFromFile (file));
        player.setLooping (false);
        player.play();

        juce::int64 clock = 0;
        const auto events = runBlocks (player, 120, clock);

        juce::int64 onSample = -1, offSample = -1;
        for (const auto& e : events)
        {
            if (e.message.isNoteOn() && e.message.getNoteNumber() == 60 && onSample < 0)
                onSample = e.absoluteSample;
            if (e.message.isNoteOff() && e.message.getNoteNumber() == 60 && offSample < 0)
                offSample = e.absoluteSample;
        }

        expectWithinAbsoluteError ((double) onSample, 400 * kSamplesPerTick, 1.0);
        expectWithinAbsoluteError ((double) offSample, 960 * kSamplesPerTick, 1.0);
    }

    void testDrumChannelSkipped()
    {
        beginTest ("Channel 10 (drums) and controllers are not played");

        const auto file = writeMidiFile (tempDir, "drums.mid",
                                         { at (juce::MidiMessage::noteOn (10, 36, 1.0f), 0),
                                           at (juce::MidiMessage::controllerEvent (1, 64, 127), 0),
                                           at (juce::MidiMessage::noteOn (2, 64, 0.7f), 100),
                                           at (juce::MidiMessage::noteOff (10, 36), 200),
                                           at (juce::MidiMessage::noteOff (2, 64), 300) });

        MidiFilePlayer player;
        player.prepare (kSampleRate);
        expect (player.loadFromFile (file));
        player.setLooping (false);
        player.play();

        juce::int64 clock = 0;
        const auto events = runBlocks (player, 60, clock);

        int melodicNotes = 0;
        for (const auto& e : events)
        {
            expect (e.message.getChannel() != 10 || ! e.message.isNoteOnOrOff(), "Drum note leaked through");
            expect (! e.message.isController(), "Controller leaked through");
            if (e.message.isNoteOn() && e.message.getNoteNumber() == 64)
                ++melodicNotes;
        }
        expectEquals (melodicNotes, 1);
    }

    void testOneShotStopsAtEnd()
    {
        beginTest ("Without looping the player stops after the file ends");

        const auto file = writeMidiFile (tempDir, "oneshot.mid",
                                         { at (juce::MidiMessage::noteOn (1, 67, 0.8f), 0),
                                           at (juce::MidiMessage::noteOff (1, 67), 480) });

        MidiFilePlayer player;
        player.prepare (kSampleRate);
        expect (player.loadFromFile (file));
        player.setLooping (false);
        player.play();

        juce::int64 clock = 0;
        const auto events = runBlocks (player, 400, clock); // ~2.1 s, file is 0.25 s + 0.25 s padding

        int noteOns = 0;
        for (const auto& e : events)
            if (e.message.isNoteOn())
                ++noteOns;

        expectEquals (noteOns, 1);
        expect (! player.isPlaying(), "Player should have stopped at the end");
    }

    void testLoopRestarts()
    {
        beginTest ("Looping replays the sequence");

        const auto file = writeMidiFile (tempDir, "loop.mid",
                                         { at (juce::MidiMessage::noteOn (1, 69, 0.8f), 0),
                                           at (juce::MidiMessage::noteOff (1, 69), 480) });

        MidiFilePlayer player;
        player.prepare (kSampleRate);
        expect (player.loadFromFile (file));
        player.setLooping (true);
        player.play();

        juce::int64 clock = 0;
        const auto events = runBlocks (player, 400, clock); // ~2.1 s with a 0.5 s loop

        int noteOns = 0;
        for (const auto& e : events)
            if (e.message.isNoteOn())
                ++noteOns;

        expect (noteOns >= 4, "Expected at least 4 loop passes, got " + juce::String (noteOns));
        expect (player.isPlaying());
    }

    void testStopReleasesOnlyPlayerNotes()
    {
        beginTest ("Stop sends note-offs for player notes only, never all-notes-off");

        const auto file = writeMidiFile (tempDir, "held.mid",
                                         { at (juce::MidiMessage::noteOn (1, 72, 0.8f), 0),
                                           at (juce::MidiMessage::noteOff (1, 72), 19200) }); // held 10 s

        MidiFilePlayer player;
        player.prepare (kSampleRate);
        expect (player.loadFromFile (file));
        player.play();

        juce::int64 clock = 0;
        runBlocks (player, 10, clock);
        player.stop();
        const auto events = runBlocks (player, 2, clock);

        bool releasedPlayerNote = false;
        for (const auto& e : events)
        {
            expect (! e.message.isAllNotesOff() && ! e.message.isAllSoundOff(), "All-notes-off would cut live notes");
            if (e.message.isNoteOff())
            {
                expectEquals (e.message.getNoteNumber(), 72);
                releasedPlayerNote = true;
            }
        }
        expect (releasedPlayerNote, "Held player note was not released on stop");
    }
};

static MidiFilePlayerTests midiFilePlayerTests;

} // namespace
