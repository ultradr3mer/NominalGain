#include <algorithm>
#include <cmath>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "plugin/MidiFilePlayer.h"
#include "plugin/NogSequence.h"
#include "plugin/OfflineWavRenderer.h"

namespace
{

using nominalgain::dsp::FilterType;
using nominalgain::dsp::SynthParameters;
using nominalgain::dsp::TimedMidiEvent;
using nominalgain::dsp::Waveform;
using nominalgain::plugin::MidiFilePlayer;
using nominalgain::plugin::NogNote;
using nominalgain::plugin::NogSequence;
using nominalgain::plugin::OfflineWavRenderer;

juce::MidiMessage atTick (juce::MidiMessage m, double ticks)
{
    m.setTimeStamp (ticks);
    return m;
}

class NogSequenceTests final : public juce::UnitTest
{
public:
    NogSequenceTests() : juce::UnitTest ("NominalGain NogSequence Tests") {}

    void runTest() override
    {
        tempDir = juce::File::createTempFile ("nominalgain-nog-tests");
        tempDir.createDirectory();

        testJsonRoundTrip();
        testJsonWithoutPatchAndSanitising();
        testFxAndUnisonKeysRoundTrip();
        testModulationKeysRoundTrip();
        testBeatToSecondsTiming();
        testRetriggerOrdering();
        testOverlapAndLoopClipping();
        testMidiImport();
        testRenderNogToWav();
        testPlayerKeepsPositionOnLiveEdit();

        tempDir.deleteRecursively();
    }

private:
    juce::File tempDir;

    static NogSequence makeHook()
    {
        NogSequence seq;
        seq.bpm = 165.0;
        seq.lengthBeats = 4.0;
        seq.notes = { { 67, 0.0, 0.75, 0.85 },
                      { 69, 1.0, 0.75, 0.80 },
                      { 70, 2.0, 0.75, 0.90 },
                      { 69, 3.0, 0.75, 0.80 } };
        return seq;
    }

    void testJsonRoundTrip()
    {
        beginTest (".nog JSON round-trip keeps notes, BPM, time signature and synthParameters");

        auto seq = makeHook();
        seq.timeSigNum = 3;
        seq.timeSigDen = 8;

        auto patch = SynthParameters::referencePluck();
        patch.waveform = Waveform::square;
        patch.filterType = FilterType::svf;
        patch.cutoffHz = 1234.5f;
        patch.resonance = 0.4f;
        patch.reverbEnabled = true;
        patch.reverbMix = 0.33f;
        patch.outputGainDb = -7.5f;
        seq.synthParameters = patch;

        const auto file = tempDir.getChildFile ("hook.nog");
        juce::String error;
        expect (seq.saveToFile (file, &error), error);

        // The file is plain JSON with the documented keys.
        const auto parsed = juce::JSON::parse (file);
        expectEquals (static_cast<int> (parsed["version"]), 1);
        expect (parsed["notes"].isArray());
        expectEquals (parsed["synthParameters"]["waveform"].toString(), juce::String ("square"));

        const auto loaded = NogSequence::loadFromFile (file, &error);
        expect (loaded.has_value(), error);
        if (! loaded.has_value())
            return;

        expectWithinAbsoluteError (loaded->bpm, 165.0, 1.0e-9);
        expectEquals (loaded->timeSigNum, 3);
        expectEquals (loaded->timeSigDen, 8);
        expectWithinAbsoluteError (loaded->lengthBeats, 4.0, 1.0e-9);
        expectEquals (static_cast<int> (loaded->notes.size()), 4);

        for (size_t i = 0; i < seq.notes.size(); ++i)
        {
            expectEquals (loaded->notes[i].pitch, seq.notes[i].pitch);
            expectWithinAbsoluteError (loaded->notes[i].startBeat, seq.notes[i].startBeat, 1.0e-9);
            expectWithinAbsoluteError (loaded->notes[i].durationBeats, seq.notes[i].durationBeats, 1.0e-9);
            expectWithinAbsoluteError (loaded->notes[i].velocity, seq.notes[i].velocity, 1.0e-9);
        }

        expect (loaded->synthParameters.has_value());
        if (loaded->synthParameters.has_value())
        {
            const auto& p = *loaded->synthParameters;
            expect (p.waveform == Waveform::square);
            expect (p.filterType == FilterType::svf);
            expectWithinAbsoluteError (p.cutoffHz, 1234.5f, 1.0e-3f);
            expectWithinAbsoluteError (p.resonance, 0.4f, 1.0e-5f);
            expect (p.reverbEnabled);
            expectWithinAbsoluteError (p.reverbMix, 0.33f, 1.0e-5f);
            expectWithinAbsoluteError (p.outputGainDb, -7.5f, 1.0e-5f);
            expectWithinAbsoluteError (p.ampDecayMs, patch.ampDecayMs, 1.0e-3f);
        }
    }

    void testJsonWithoutPatchAndSanitising()
    {
        beginTest (".nog without synthParameters loads notes only; out-of-range values are clamped");

        const auto parsed = NogSequence::fromJsonString (
            R"({ "version": 1, "bpm": 9999, "lengthBeats": 8,
                 "notes": [ { "pitch": 200, "startBeat": -1, "durationBeats": 0, "velocity": 3 },
                            { "pitch": 60, "startBeat": 2, "durationBeats": 1, "velocity": 0.5 } ] })");
        expect (parsed.has_value());
        if (! parsed.has_value())
            return;

        expect (! parsed->synthParameters.has_value());
        expectWithinAbsoluteError (parsed->bpm, NogSequence::kMaxBpm, 1.0e-9);
        expectEquals (parsed->timeSigNum, 4);
        expectEquals (parsed->notes[0].pitch, 127);
        expectWithinAbsoluteError (parsed->notes[0].startBeat, 0.0, 1.0e-9);
        expect (parsed->notes[0].durationBeats > 0.0);
        expectWithinAbsoluteError (parsed->notes[0].velocity, 1.0, 1.0e-9);

        juce::String error;
        expect (! NogSequence::fromJsonString ("{ not json", &error).has_value());
        expect (error.isNotEmpty());
        expect (! NogSequence::fromJsonString (R"({ "version": 99 })", &error).has_value());
    }

    void testFxAndUnisonKeysRoundTrip()
    {
        beginTest (".nog synthParameters round-trip unison/delay/sidechain keys; old files keep the defaults");

        auto patch = SynthParameters::tranceSupersaw();
        patch.unisonVoices = 5;
        patch.unisonDetune = 0.42f;
        patch.stereoSpread = 0.66f;
        patch.midLayerMix = 0.15f;
        patch.reverbLowCutHz = 310.0f;
        patch.delayEnabled = true;
        patch.delayDivision = nominalgain::dsp::DelayDivision::quarter;
        patch.delayFeedback = 0.55f;
        patch.delayMix = 0.31f;
        patch.sidechainEnabled = true;
        patch.sidechainDepth = 0.7f;
        patch.drive = 0.58f;

        const auto json = NogSequence::synthParametersToVar (patch);
        expectEquals (json["delayDivision"].toString(), juce::String ("1/4"));
        expectEquals (static_cast<int> (json["unisonVoices"]), 5);

        // Through a real JSON string, as in a file.
        const auto p = NogSequence::synthParametersFromVar (juce::JSON::parse (juce::JSON::toString (json)));
        expectEquals (p.unisonVoices, 5);
        expectWithinAbsoluteError (p.unisonDetune, 0.42f, 1.0e-5f);
        expectWithinAbsoluteError (p.stereoSpread, 0.66f, 1.0e-5f);
        expectWithinAbsoluteError (p.midLayerMix, 0.15f, 1.0e-5f);
        expectWithinAbsoluteError (p.reverbLowCutHz, 310.0f, 1.0e-3f);
        expect (p.delayEnabled);
        expect (p.delayDivision == nominalgain::dsp::DelayDivision::quarter);
        expectWithinAbsoluteError (p.delayFeedback, 0.55f, 1.0e-5f);
        expectWithinAbsoluteError (p.delayMix, 0.31f, 1.0e-5f);
        expect (p.sidechainEnabled);
        expectWithinAbsoluteError (p.sidechainDepth, 0.7f, 1.0e-5f);
        expectWithinAbsoluteError (p.drive, 0.58f, 1.0e-5f);

        // A patch written before these keys existed loads as the plain dry single saw.
        const auto old = NogSequence::synthParametersFromVar (juce::JSON::parse (
            R"({ "waveform": "saw", "cutoff": 900.0, "reverbEnabled": true })"));
        const auto defaults = SynthParameters::referencePluck();
        expectEquals (old.unisonVoices, 1);
        expectWithinAbsoluteError (old.stereoSpread, 0.0f, 1.0e-9f);
        expect (! old.delayEnabled);
        expect (! old.sidechainEnabled);
        expect (old.delayDivision == defaults.delayDivision);
        expectWithinAbsoluteError (old.reverbLowCutHz, defaults.reverbLowCutHz, 1.0e-3f);

        // Out-of-range values are clamped; "3/16" and numeric divisions are accepted.
        const auto wild = NogSequence::synthParametersFromVar (juce::JSON::parse (
            R"({ "unisonVoices": 12, "delayFeedback": 2.0, "sidechainDepth": -1, "delayDivision": "3/16" })"));
        expectEquals (wild.unisonVoices, 7);
        expectWithinAbsoluteError (wild.delayFeedback, 0.85f, 1.0e-6f);
        expectWithinAbsoluteError (wild.sidechainDepth, 0.0f, 1.0e-6f);
        expect (wild.delayDivision == nominalgain::dsp::DelayDivision::dottedEighth);
        const auto numeric = NogSequence::synthParametersFromVar (juce::JSON::parse (R"({ "delayDivision": 0 })"));
        expect (numeric.delayDivision == nominalgain::dsp::DelayDivision::eighth);
    }

    void testModulationKeysRoundTrip()
    {
        beginTest (".nog synthParameters round-trip pitch envelope + LFO keys; old files keep them off; values clamp");

        auto patch = SynthParameters::hardPluck();
        patch.pitchEnvSemitones = 3.7f;
        patch.pitchEnvDecayMs = 42.5f;
        patch.lfoRateHz = 6.25f;
        patch.lfoToPitchCents = 11.5f;
        patch.lfoToFilterOct = 0.33f;

        const auto json = NogSequence::synthParametersToVar (patch);
        for (const auto* key : { "pitchEnvAmount", "pitchEnvDecay", "lfoRate", "lfoToPitch", "lfoToFilter" })
            expect (json.hasProperty (key), juce::String ("missing key ") + key);

        const auto p = NogSequence::synthParametersFromVar (juce::JSON::parse (juce::JSON::toString (json)));
        expectWithinAbsoluteError (p.pitchEnvSemitones, 3.7f, 1.0e-5f);
        expectWithinAbsoluteError (p.pitchEnvDecayMs, 42.5f, 1.0e-4f);
        expectWithinAbsoluteError (p.lfoRateHz, 6.25f, 1.0e-5f);
        expectWithinAbsoluteError (p.lfoToPitchCents, 11.5f, 1.0e-4f);
        expectWithinAbsoluteError (p.lfoToFilterOct, 0.33f, 1.0e-5f);

        // Older files (no modulation keys) load with both modulations off.
        const auto old = NogSequence::synthParametersFromVar (juce::JSON::parse (
            R"({ "waveform": "saw", "cutoff": 1500.0, "drive": 0.55 })"));
        const auto defaults = SynthParameters::referencePluck();
        expectWithinAbsoluteError (old.pitchEnvSemitones, 0.0f, 1.0e-9f);
        expectWithinAbsoluteError (old.lfoToPitchCents, 0.0f, 1.0e-9f);
        expectWithinAbsoluteError (old.lfoToFilterOct, 0.0f, 1.0e-9f);
        expectWithinAbsoluteError (old.pitchEnvDecayMs, defaults.pitchEnvDecayMs, 1.0e-6f);
        expectWithinAbsoluteError (old.lfoRateHz, defaults.lfoRateHz, 1.0e-6f);

        const auto wild = NogSequence::synthParametersFromVar (juce::JSON::parse (
            R"({ "pitchEnvAmount": 99, "pitchEnvDecay": 1, "lfoRate": 100, "lfoToPitch": -5, "lfoToFilter": 9 })"));
        expectWithinAbsoluteError (wild.pitchEnvSemitones, 24.0f, 1.0e-6f);
        expectWithinAbsoluteError (wild.pitchEnvDecayMs, 5.0f, 1.0e-6f);
        expectWithinAbsoluteError (wild.lfoRateHz, 15.0f, 1.0e-6f);
        expectWithinAbsoluteError (wild.lfoToPitchCents, 0.0f, 1.0e-6f);
        expectWithinAbsoluteError (wild.lfoToFilterOct, 1.5f, 1.0e-6f);
    }

    void testBeatToSecondsTiming()
    {
        beginTest ("toTimedMidiEvents converts beats to seconds at the pattern BPM");

        NogSequence seq;
        seq.bpm = 120.0; // 0.5 s per beat
        seq.lengthBeats = 8.0;
        seq.notes = { { 60, 1.0, 0.5, 0.8 }, { 64, 2.5, 1.5, 0.6 } };

        double duration = 0.0;
        const auto events = seq.toTimedMidiEvents (&duration);

        expectWithinAbsoluteError (duration, 4.0, 1.0e-9);
        expectEquals (static_cast<int> (events.size()), 4);
        expectWithinAbsoluteError (events[0].timeSeconds, 0.5, 1.0e-9);
        expect (events[0].message.isNoteOn() && events[0].message.getNoteNumber() == 60);
        expectWithinAbsoluteError (events[1].timeSeconds, 0.75, 1.0e-9);
        expect (events[1].message.isNoteOff() && events[1].message.getNoteNumber() == 60);
        expectWithinAbsoluteError (events[2].timeSeconds, 1.25, 1.0e-9);
        expectWithinAbsoluteError (events[3].timeSeconds, 2.0, 1.0e-9);
        expectWithinAbsoluteError (events[2].message.getFloatVelocity(), 0.6f, 0.01f);

        for (const auto& e : events)
            expectWithinAbsoluteError (e.message.getTimeStamp(), e.timeSeconds, 1.0e-12);

        seq.bpm = 140.0;
        seq.toTimedMidiEvents (&duration);
        expectWithinAbsoluteError (duration, 8.0 * 60.0 / 140.0, 1.0e-9);
    }

    void testRetriggerOrdering()
    {
        beginTest ("Same-pitch note ending where the next starts: note-off precedes note-on");

        NogSequence seq;
        seq.bpm = 120.0;
        seq.lengthBeats = 4.0;
        // Deliberately stored out of order.
        seq.notes = { { 62, 1.0, 1.0, 0.7 }, { 62, 0.0, 1.0, 0.9 } };

        const auto events = seq.toTimedMidiEvents();
        expectEquals (static_cast<int> (events.size()), 4);
        expect (events[0].message.isNoteOn());
        expectWithinAbsoluteError (events[1].timeSeconds, 0.5, 1.0e-9);
        expectWithinAbsoluteError (events[2].timeSeconds, 0.5, 1.0e-9);
        expect (events[1].message.isNoteOff(), "note-off must come first at the shared time");
        expect (events[2].message.isNoteOn());
        expect (events[3].message.isNoteOff());

        for (size_t i = 1; i < events.size(); ++i)
            expect (events[i].timeSeconds >= events[i - 1].timeSeconds);
    }

    void testOverlapAndLoopClipping()
    {
        beginTest ("Overlapping same-pitch notes are shortened; notes are clipped to lengthBeats");

        NogSequence seq;
        seq.bpm = 60.0; // 1 s per beat
        seq.lengthBeats = 4.0;
        seq.notes = { { 65, 0.0, 3.0, 0.8 },   // overlaps the next 65 -> ends at 1.0
                      { 65, 1.0, 1.0, 0.8 },
                      { 70, 3.5, 2.0, 0.8 },   // clipped to end at 4.0
                      { 72, 4.0, 1.0, 0.8 } }; // starts at the loop end -> skipped

        const auto events = seq.toTimedMidiEvents();
        expectEquals (static_cast<int> (events.size()), 6);

        int sounding65 = 0;
        for (const auto& e : events)
        {
            expect (e.message.getNoteNumber() != 72);
            expect (e.timeSeconds <= 4.0 + 1.0e-9);
            if (e.message.getNoteNumber() == 65)
            {
                sounding65 += e.message.isNoteOn() ? 1 : -1;
                expect (sounding65 >= 0 && sounding65 <= 1, "same-pitch notes must not overlap");
            }
        }
        expectEquals (sounding65, 0);
    }

    juce::File writeMidi (const juce::String& fileName, double bpm, const std::vector<juce::MidiMessage>& messages)
    {
        juce::MidiMessageSequence track;
        auto tempo = juce::MidiMessage::tempoMetaEvent (static_cast<int> (std::lround (60.0e6 / bpm)));
        tempo.setTimeStamp (0.0);
        track.addEvent (tempo);
        for (const auto& m : messages)
            track.addEvent (m);
        track.updateMatchedPairs();

        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (960);
        midiFile.addTrack (track);

        auto file = tempDir.getChildFile (fileName);
        file.deleteFile();
        juce::FileOutputStream out (file);
        midiFile.writeTo (out);
        out.flush();
        return file;
    }

    void testMidiImport()
    {
        beginTest (".mid import: beats from the file tempo, drums skipped, length rounded to bars");

        const auto midi = writeMidi ("import.mid", 150.0,
                                     {
                                         atTick (juce::MidiMessage::noteOn (1, 67, 0.8f), 0),
                                         atTick (juce::MidiMessage::noteOff (1, 67), 480),
                                         atTick (juce::MidiMessage::noteOn (2, 70, 0.5f), 960),
                                         atTick (juce::MidiMessage::noteOff (2, 70), 2400),
                                         atTick (juce::MidiMessage::noteOn (1, 67, 0.9f), 4800),
                                         atTick (juce::MidiMessage::noteOff (1, 67), 5280),
                                         atTick (juce::MidiMessage::noteOn (10, 36, 1.0f), 0),
                                         atTick (juce::MidiMessage::noteOff (10, 36), 240)
                                     });

        juce::String error;
        const auto imported = NogSequence::fromMidiFile (midi, 0.0, &error);
        expect (imported.has_value(), error);
        if (! imported.has_value())
            return;

        expectWithinAbsoluteError (imported->bpm, 150.0, 0.01);
        expectEquals (static_cast<int> (imported->notes.size()), 3);
        expectWithinAbsoluteError (imported->lengthBeats, 8.0, 1.0e-9); // last note ends at beat 5.5 -> 2 bars

        for (const auto& n : imported->notes)
            expect (n.pitch != 36, "GM drum channel notes must be skipped");

        const auto& first = imported->notes[0];
        expectEquals (first.pitch, 67);
        expectWithinAbsoluteError (first.startBeat, 0.0, 1.0e-3);
        expectWithinAbsoluteError (first.durationBeats, 0.5, 1.0e-3);
        expectWithinAbsoluteError (first.velocity, 0.8, 0.01);

        const auto& second = imported->notes[1];
        expectEquals (second.pitch, 70);
        expectWithinAbsoluteError (second.startBeat, 1.0, 1.0e-3);
        expectWithinAbsoluteError (second.durationBeats, 1.5, 1.0e-3);

        // Playing the import at its own BPM reproduces the .mid timing (seconds).
        std::vector<TimedMidiEvent> midiEvents;
        double midiEnd = 0.0;
        expect (OfflineWavRenderer::loadMidiEventsFromFile (midi, midiEvents, midiEnd, true));
        const auto nogEvents = imported->toTimedMidiEvents();
        expectEquals (static_cast<int> (nogEvents.size()), static_cast<int> (midiEvents.size()));
        for (size_t i = 0; i < std::min (nogEvents.size(), midiEvents.size()); ++i)
            expectWithinAbsoluteError (nogEvents[i].timeSeconds, midiEvents[i].timeSeconds, 1.0e-3);

        // Explicit BPM: seconds are converted at that tempo.
        const auto at75 = NogSequence::fromMidiFile (midi, 75.0);
        expect (at75.has_value());
        if (at75.has_value())
            expectWithinAbsoluteError (at75->notes[1].startBeat, 0.5, 1.0e-3);

        expect (! NogSequence::fromMidiFile (tempDir.getChildFile ("missing.mid"), 0.0).has_value());
    }

    void testRenderNogToWav()
    {
        beginTest (".nog pattern renders through OfflineWavRenderer to a valid 24-bit stereo WAV");

        const auto seq = makeHook();
        double duration = 0.0;
        const auto events = seq.toTimedMidiEvents (&duration);

        const auto wav = tempDir.getChildFile ("hook.wav");
        juce::String error;
        int samples = 0;
        expect (OfflineWavRenderer::renderEventsToWavFile (events, duration, -1.0, 48000.0,
                                                           SynthParameters::referencePluck(), wav,
                                                           &samples, nullptr, &error), error);

        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (wav.createInputStream().release(), true));
        expect (reader != nullptr);
        if (reader == nullptr)
            return;

        expectEquals (static_cast<int> (reader->sampleRate), 48000);
        expectEquals (static_cast<int> (reader->numChannels), 2);
        expectEquals (static_cast<int> (reader->bitsPerSample), 24);
        expectEquals (static_cast<int> (reader->lengthInSamples), samples);
        expect (reader->lengthInSamples >= static_cast<juce::int64> (duration * 48000.0));

        juce::AudioBuffer<float> buf (2, static_cast<int> (reader->lengthInSamples));
        reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);

        float peak = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* data = buf.getReadPointer (ch);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                expect (std::isfinite (data[i]));
                peak = std::max (peak, std::abs (data[i]));
            }
        }
        expect (peak > 0.05f && peak <= 1.0f, "peak " + juce::String (peak));

        // Each of the 4 notes starts a pluck: there is energy right after every beat.
        const double secPerBeat = seq.getSecondsPerBeat();
        const auto* left = buf.getReadPointer (0);
        for (int beat = 0; beat < 4; ++beat)
        {
            const int start = static_cast<int> ((beat * secPerBeat + 0.01) * 48000.0);
            float local = 0.0f;
            for (int i = start; i < start + 2400 && i < buf.getNumSamples(); ++i)
                local = std::max (local, std::abs (left[i]));
            expect (local > 0.02f, "silent after beat " + juce::String (beat));
        }
    }

    void testPlayerKeepsPositionOnLiveEdit()
    {
        beginTest ("MidiFilePlayer::loadFromNog live edit keeps the playhead; a fresh load rewinds");

        constexpr double sr = 48000.0;
        constexpr int block = 480; // 10 ms
        MidiFilePlayer player;
        player.prepare (sr);

        auto seq = makeHook();
        seq.bpm = 120.0; // 4 beats = 2 s
        player.loadFromNog (seq, "hook.nog");
        expect (player.hasPlayableSequence());
        expectWithinAbsoluteError (player.getDurationSeconds(), 2.0, 1.0e-9);
        expectEquals (player.getLoadedFileName(), juce::String ("hook.nog"));

        player.play();
        juce::MidiBuffer midi;
        for (int i = 0; i < 70; ++i) // 0.7 s
        {
            midi.clear();
            player.fillMidiBuffer (midi, block);
        }
        expectWithinAbsoluteError (player.getPositionSeconds(), 0.7, 1.0e-6);

        seq.notes[2].pitch = 72;
        player.loadFromNog (seq, "hook.nog", true);
        midi.clear();
        player.fillMidiBuffer (midi, block);
        expectWithinAbsoluteError (player.getPositionSeconds(), 0.71, 1.0e-6);

        // Continue to beat 2 (1.0 s): the edited pitch 72 must be emitted, pitch 70 must not.
        bool saw72 = false, saw70 = false;
        for (int i = 0; i < 40; ++i)
        {
            midi.clear();
            player.fillMidiBuffer (midi, block);
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    saw72 = saw72 || m.getNoteNumber() == 72;
                    saw70 = saw70 || m.getNoteNumber() == 70;
                }
            }
        }
        expect (saw72);
        expect (! saw70);

        player.loadFromNog (seq, "other.nog", false);
        midi.clear();
        player.fillMidiBuffer (midi, block);
        expectWithinAbsoluteError (player.getPositionSeconds(), 0.01, 1.0e-6);

        // An empty pattern is not playable.
        NogSequence empty;
        player.stop();
        player.loadFromNog (empty, "empty.nog");
        expect (! player.hasPlayableSequence());
        player.play();
        expect (! player.isPlaying());
    }
};

static NogSequenceTests nogSequenceTests;

} // namespace
