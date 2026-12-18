#include <juce_core/juce_core.h>

#include "plugin/PresetFile.h"

namespace
{

using nominalgain::dsp::SynthParameters;
using nominalgain::plugin::PresetFile;

class PresetFileTests final : public juce::UnitTest
{
public:
    PresetFileTests() : juce::UnitTest ("NominalGain PresetFile Tests") {}

    void runTest() override
    {
        testJsonRoundTrip();
        testRejectsForeignOrNewerFiles();
        testSaveListAndLoad();
    }

private:
    void testJsonRoundTrip()
    {
        beginTest ("User preset JSON round-trips name and patch, never the tempo");

        auto patch = SynthParameters::wideDriveLead();
        patch.lfoToPitchCents = 6.5f;
        patch.pitchEnvSemitones = 1.5f;
        patch.tempoBpm = 99.0f;

        const auto text = PresetFile::toJsonString ("  My Lead ", patch);
        expect (! text.contains ("tempo"));

        const auto preset = PresetFile::fromJsonString (text);
        expect (preset.has_value());
        if (! preset.has_value())
            return;

        const auto& p = preset->params;
        expectEquals (preset->name, juce::String ("My Lead"));
        expectEquals (p.unisonVoices, 4);
        expectWithinAbsoluteError (p.cutoffHz, 4920.0f, 1.0e-3f);
        expectWithinAbsoluteError (p.drive, 1.0f, 1.0e-6f);
        expectWithinAbsoluteError (p.filterAttackMs, 56.0f, 1.0e-4f);
        expectWithinAbsoluteError (p.reverbLowCutHz, 42.0f, 1.0e-4f);
        expectWithinAbsoluteError (p.outputGainDb, -9.5f, 1.0e-4f);
        expectWithinAbsoluteError (p.lfoToPitchCents, 6.5f, 1.0e-4f);
        expectWithinAbsoluteError (p.pitchEnvSemitones, 1.5f, 1.0e-5f);
        expect (p.reverbEnabled);
        expect (! p.delayEnabled);
        expectWithinAbsoluteError (p.tempoBpm, SynthParameters().tempoBpm, 1.0e-6f);
    }

    void testRejectsForeignOrNewerFiles()
    {
        beginTest ("Non-preset JSON, newer versions and missing patches are rejected with a message");

        juce::String error;
        expect (! PresetFile::fromJsonString ("{ nope", &error).has_value());
        expect (error.isNotEmpty());

        error.clear();
        expect (! PresetFile::fromJsonString (R"({ "version": 1, "bpm": 140, "notes": [] })", &error).has_value());
        expect (error.isNotEmpty());

        error.clear();
        expect (! PresetFile::fromJsonString (
                    R"({ "format": "NominalGainPreset", "version": 99, "synthParameters": {} })", &error).has_value());
        expect (error.contains ("newer"));

        error.clear();
        expect (! PresetFile::fromJsonString (R"({ "format": "NominalGainPreset", "version": 1 })", &error).has_value());
        expect (error.isNotEmpty());

        // Missing keys fall back to Reference Pluck.
        const auto sparse = PresetFile::fromJsonString (
            R"({ "format": "NominalGainPreset", "version": 1, "synthParameters": { "cutoff": 1234 } })");
        expect (sparse.has_value());
        if (sparse.has_value())
        {
            expectWithinAbsoluteError (sparse->params.cutoffHz, 1234.0f, 1.0e-3f);
            expectEquals (sparse->params.unisonVoices, SynthParameters::referencePluck().unisonVoices);
        }
    }

    void testSaveListAndLoad()
    {
        beginTest ("Presets save into a folder, list sorted by name, load back; file names are sanitised");

        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("NominalGainPresetTest_" + juce::String (juce::Random::getSystemRandom().nextInt64()));
        expect (! dir.exists());

        const auto fileB = PresetFile::fileForName (dir, "b lead");
        const auto fileA = PresetFile::fileForName (dir, "A Pad");
        expect (PresetFile::save (fileB, "b lead", SynthParameters::hardPluck()));
        expect (PresetFile::save (fileA, "A Pad", SynthParameters::tranceSupersaw()));
        expect (dir.getChildFile ("notes.txt").replaceWithText ("not a preset"));

        const auto files = PresetFile::listPresets (dir);
        expectEquals (files.size(), 2);
        if (files.size() == 2)
        {
            expectEquals (files[0].getFileName(), juce::String ("A Pad.ngpreset"));
            expectEquals (files[1].getFileName(), juce::String ("b lead.ngpreset"));
        }

        const auto loaded = PresetFile::load (fileB);
        expect (loaded.has_value());
        if (loaded.has_value())
        {
            expectEquals (loaded->name, juce::String ("b lead"));
            expectWithinAbsoluteError (loaded->params.drive, SynthParameters::hardPluck().drive, 1.0e-6f);
        }

        expect (! PresetFile::load (dir.getChildFile ("missing.ngpreset")).has_value());

        expect (PresetFile::fileForName (dir, "a/b:c").getParentDirectory() == dir);
        expect (! PresetFile::fileForName (dir, "a/b:c").getFileName().containsAnyOf ("/:"));
        expectEquals (PresetFile::fileForName (dir, "  ").getFileName(), juce::String ("Preset.ngpreset"));
        expectEquals (PresetFile::fileForName (dir, "..").getFileName(), juce::String ("Preset.ngpreset"));

        expect (dir.deleteRecursively());
    }
};

static PresetFileTests presetFileTests;

} // namespace
