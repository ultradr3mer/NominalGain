#include "plugin/PresetFile.h"
#include "plugin/NogSequence.h"

#include <algorithm>

namespace nominalgain::plugin
{

juce::String PresetFile::toJsonString (const juce::String& name, const nominalgain::dsp::SynthParameters& params)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("format", kFormatTag);
    obj->setProperty ("version", kFormatVersion);
    obj->setProperty ("name", name.trim());
    obj->setProperty ("synthParameters", NogSequence::synthParametersToVar (params));
    return juce::JSON::toString (juce::var (obj));
}

std::optional<UserPreset> PresetFile::fromJsonString (const juce::String& text, juce::String* errorOut)
{
    auto fail = [errorOut] (const juce::String& message) -> std::optional<UserPreset>
    {
        if (errorOut != nullptr)
            *errorOut = message;
        return std::nullopt;
    };

    juce::var json;
    const auto parsed = juce::JSON::parse (text, json);
    if (parsed.failed() || ! json.isObject())
        return fail ("Not a JSON object");

    if (json["format"].toString() != kFormatTag)
        return fail ("Not a NominalGain preset");

    if (static_cast<int> (json.getProperty ("version", 0)) > kFormatVersion)
        return fail ("Preset was written by a newer NominalGain");

    const auto& synth = json["synthParameters"];
    if (! synth.isObject())
        return fail ("Preset has no synthParameters");

    UserPreset preset;
    preset.name = json["name"].toString().trim();
    preset.params = NogSequence::synthParametersFromVar (synth);
    return preset;
}

bool PresetFile::save (const juce::File& file, const juce::String& name,
                       const nominalgain::dsp::SynthParameters& params, juce::String* errorOut)
{
    if (! file.getParentDirectory().createDirectory().wasOk()
        || ! file.replaceWithText (toJsonString (name, params)))
    {
        if (errorOut != nullptr)
            *errorOut = "Could not write " + file.getFullPathName();
        return false;
    }
    return true;
}

std::optional<UserPreset> PresetFile::load (const juce::File& file, juce::String* errorOut)
{
    if (! file.existsAsFile())
    {
        if (errorOut != nullptr)
            *errorOut = "File not found: " + file.getFullPathName();
        return std::nullopt;
    }

    auto preset = fromJsonString (file.loadFileAsString(), errorOut);
    if (preset.has_value() && preset->name.isEmpty())
        preset->name = file.getFileNameWithoutExtension();
    return preset;
}

juce::File PresetFile::getDefaultDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("NominalGain")
        .getChildFile ("Presets");
}

juce::Array<juce::File> PresetFile::listPresets (const juce::File& directory)
{
    auto files = directory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension);
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileName().compareIgnoreCase (b.getFileName()) < 0;
    });
    return files;
}

juce::File PresetFile::fileForName (const juce::File& directory, const juce::String& name)
{
    auto base = juce::File::createLegalFileName (name.trim()).trim();
    base = base.trimCharactersAtStart (".");
    if (base.isEmpty())
        base = "Preset";
    return directory.getChildFile (base + kExtension);
}

} // namespace nominalgain::plugin
