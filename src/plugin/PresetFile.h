#pragma once

#include <optional>
#include <juce_core/juce_core.h>
#include "dsp/SynthParameters.h"

namespace nominalgain::plugin
{

/**
 * User presets: one plain-JSON file per sound, `<name>.ngpreset`:
 *
 *   { "format": "NominalGainPreset", "version": 1, "name": "My Lead",
 *     "synthParameters": { "waveform": "saw", "cutoff": 850.0, ... } }
 *
 * `synthParameters` is exactly the `.nog` block (keys = APVTS IDs, missing keys fall back to
 * "Reference Pluck", values clamped), so presets stay readable by older and newer builds.
 * Like factory presets, a user preset never carries the tempo.
 */
struct UserPreset
{
    juce::String name;
    nominalgain::dsp::SynthParameters params;
};

class PresetFile
{
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatTag = "NominalGainPreset";
    static constexpr const char* kExtension = ".ngpreset";

    static juce::String toJsonString (const juce::String& name, const nominalgain::dsp::SynthParameters& params);
    static std::optional<UserPreset> fromJsonString (const juce::String& text, juce::String* errorOut = nullptr);

    static bool save (const juce::File& file, const juce::String& name,
                      const nominalgain::dsp::SynthParameters& params, juce::String* errorOut = nullptr);
    static std::optional<UserPreset> load (const juce::File& file, juce::String* errorOut = nullptr);

    /** ~/.config/NominalGain/Presets on Linux (not created here). */
    static juce::File getDefaultDirectory();

    /** All `*.ngpreset` files directly in `directory`, sorted by file name (case-insensitive). */
    static juce::Array<juce::File> listPresets (const juce::File& directory);

    /** A safe file name for `name` in `directory` (illegal characters removed, never empty). */
    static juce::File fileForName (const juce::File& directory, const juce::String& name);
};

} // namespace nominalgain::plugin
