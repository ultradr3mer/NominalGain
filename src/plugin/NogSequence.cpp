#include "plugin/NogSequence.h"
#include "plugin/OfflineWavRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace nominalgain::plugin
{

namespace
{

using nominalgain::dsp::DelayDivision;
using nominalgain::dsp::FilterType;
using nominalgain::dsp::SynthParameters;
using nominalgain::dsp::TimedMidiEvent;
using nominalgain::dsp::Waveform;

constexpr double kMinVelocity = 1.0 / 127.0; // a note-on with velocity 0 would be a note-off

double finiteOr (double value, double fallback) noexcept
{
    return std::isfinite (value) ? value : fallback;
}

double readDouble (const juce::var& obj, const juce::Identifier& key, double fallback)
{
    const auto& v = obj[key];
    if (v.isVoid() || v.isUndefined() || ! (v.isDouble() || v.isInt() || v.isInt64() || v.isBool()))
        return fallback;
    return finiteOr (static_cast<double> (v), fallback);
}

int readInt (const juce::var& obj, const juce::Identifier& key, int fallback)
{
    const auto& v = obj[key];
    if (v.isVoid() || v.isUndefined() || ! (v.isDouble() || v.isInt() || v.isInt64()))
        return fallback;
    const double d = static_cast<double> (v);
    return std::isfinite (d) ? static_cast<int> (std::lround (d)) : fallback;
}

float readParam (const juce::var& obj, const char* key, float fallback, float lo, float hi)
{
    const double d = readDouble (obj, key, static_cast<double> (fallback));
    return juce::jlimit (lo, hi, static_cast<float> (d));
}

/** Float -> double without binary noise in the JSON (0.22f -> 0.22, not 0.2199999988). */
const char* delayDivisionToString (DelayDivision d) noexcept
{
    switch (d)
    {
        case DelayDivision::eighth:  return "1/8";
        case DelayDivision::quarter: return "1/4";
        case DelayDivision::dottedEighth: break;
    }
    return "3/16";
}

DelayDivision delayDivisionFromVar (const juce::var& v, DelayDivision fallback)
{
    if (v.isString())
    {
        const auto text = v.toString().trim().toLowerCase();
        if (text == "1/8")
            return DelayDivision::eighth;
        if (text == "1/4")
            return DelayDivision::quarter;
        if (text == "3/16" || text == "1/8d" || text == "1/8.")
            return DelayDivision::dottedEighth;
        return fallback;
    }
    if (v.isInt() || v.isInt64() || v.isDouble())
        return static_cast<DelayDivision> (juce::jlimit (0, 2, static_cast<int> (v)));
    return fallback;
}

double tidyFloat (float value) noexcept
{
    return std::round (static_cast<double> (value) * 1.0e6) / 1.0e6;
}

/** Rounds tiny float noise away (1/3840 of a beat = 1/960 of a 16th). */
double tidyBeat (double beat) noexcept
{
    return std::round (beat * 3840.0) / 3840.0;
}

} // namespace

double NogSequence::getBeatsPerBar() const noexcept
{
    const int den = timeSigDen > 0 ? timeSigDen : 4;
    return static_cast<double> (std::max (1, timeSigNum)) * 4.0 / static_cast<double> (den);
}

double NogSequence::getLastNoteEndBeat() const noexcept
{
    double end = 0.0;
    for (const auto& n : notes)
        end = std::max (end, n.getEndBeat());
    return end;
}

void NogSequence::sanitise()
{
    version = kFormatVersion;
    bpm = juce::jlimit (kMinBpm, kMaxBpm, finiteOr (bpm, kDefaultBpm));
    timeSigNum = juce::jlimit (1, 32, timeSigNum);

    static constexpr std::array<int, 6> validDenominators { 1, 2, 4, 8, 16, 32 };
    if (std::find (validDenominators.begin(), validDenominators.end(), timeSigDen) == validDenominators.end())
        timeSigDen = 4;

    lengthBeats = juce::jlimit (kMinDurationBeats, kMaxLengthBeats, finiteOr (lengthBeats, kDefaultLengthBeats));

    notes.erase (std::remove_if (notes.begin(), notes.end(),
                                 [] (const NogNote& n)
                                 {
                                     return ! std::isfinite (n.startBeat) || ! std::isfinite (n.durationBeats);
                                 }),
                 notes.end());

    for (auto& n : notes)
    {
        n.pitch = juce::jlimit (0, 127, n.pitch);
        n.startBeat = juce::jlimit (0.0, kMaxLengthBeats, n.startBeat);
        n.durationBeats = juce::jlimit (kMinDurationBeats, kMaxLengthBeats, n.durationBeats);
        n.velocity = juce::jlimit (kMinVelocity, 1.0, finiteOr (n.velocity, 0.8));
    }

    std::stable_sort (notes.begin(), notes.end(),
                      [] (const NogNote& a, const NogNote& b)
                      {
                          if (a.startBeat < b.startBeat || b.startBeat < a.startBeat)
                              return a.startBeat < b.startBeat;
                          return a.pitch < b.pitch;
                      });
}

std::vector<TimedMidiEvent> NogSequence::toTimedMidiEvents (double* durationSecondsOut) const
{
    NogSequence clean (*this);
    clean.sanitise();

    // Clip to the loop length.
    std::vector<NogNote> playable;
    playable.reserve (clean.notes.size());
    for (auto n : clean.notes)
    {
        if (n.startBeat >= clean.lengthBeats)
            continue;
        n.durationBeats = std::min (n.durationBeats, clean.lengthBeats - n.startBeat);
        playable.push_back (n);
    }

    // Per pitch: a note may not outlast the start of the next note of the same pitch,
    // otherwise the earlier note-off would cut the later note short.
    std::stable_sort (playable.begin(), playable.end(),
                      [] (const NogNote& a, const NogNote& b)
                      {
                          if (a.pitch != b.pitch)
                              return a.pitch < b.pitch;
                          return a.startBeat < b.startBeat;
                      });

    for (size_t i = 0; i + 1 < playable.size(); ++i)
    {
        auto& cur = playable[i];
        const auto& next = playable[i + 1];
        if (next.pitch == cur.pitch && cur.getEndBeat() > next.startBeat)
            cur.durationBeats = next.startBeat - cur.startBeat; // may become 0 for duplicates
    }

    struct Pending
    {
        double beat;
        bool isOn;
        int pitch;
        float velocity;
    };

    std::vector<Pending> pending;
    pending.reserve (playable.size() * 2);
    for (const auto& n : playable)
    {
        if (n.durationBeats <= 0.0)
            continue; // exact duplicate start on the same pitch: the later copy wins

        pending.push_back ({ n.startBeat, true, n.pitch, static_cast<float> (n.velocity) });
        pending.push_back ({ n.getEndBeat(), false, n.pitch, 0.0f });
    }

    std::stable_sort (pending.begin(), pending.end(),
                      [] (const Pending& a, const Pending& b)
                      {
                          if (a.beat < b.beat || b.beat < a.beat)
                              return a.beat < b.beat;
                          if (a.isOn != b.isOn)
                              return ! a.isOn; // note-off first
                          return a.pitch < b.pitch;
                      });

    std::vector<TimedMidiEvent> events;
    events.reserve (pending.size());
    for (const auto& p : pending)
    {
        const double t = clean.beatsToSeconds (p.beat);
        auto msg = p.isOn ? juce::MidiMessage::noteOn (1, p.pitch, p.velocity)
                          : juce::MidiMessage::noteOff (1, p.pitch);
        msg.setTimeStamp (t);
        events.push_back ({ t, msg });
    }

    if (durationSecondsOut != nullptr)
        *durationSecondsOut = clean.getDurationSeconds();

    return events;
}

//==============================================================================
juce::var NogSequence::synthParametersToVar (const SynthParameters& p)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("waveform", p.waveform == Waveform::square ? "square" : "saw");
    obj->setProperty ("filterType", p.filterType == FilterType::svf ? "svf" : "ladder");
    obj->setProperty ("cutoff", tidyFloat (p.cutoffHz));
    obj->setProperty ("resonance", tidyFloat (p.resonance));
    obj->setProperty ("filterEnvAmount", tidyFloat (p.filterEnvOctaves));
    obj->setProperty ("velocityToFilter", tidyFloat (p.velocityToFilter));
    obj->setProperty ("drive", tidyFloat (p.drive));
    obj->setProperty ("filterAttack", tidyFloat (p.filterAttackMs));
    obj->setProperty ("filterDecay", tidyFloat (p.filterDecayMs));
    obj->setProperty ("filterSustain", tidyFloat (p.filterSustain));
    obj->setProperty ("filterRelease", tidyFloat (p.filterReleaseMs));
    obj->setProperty ("ampAttack", tidyFloat (p.ampAttackMs));
    obj->setProperty ("ampDecay", tidyFloat (p.ampDecayMs));
    obj->setProperty ("ampSustain", tidyFloat (p.ampSustain));
    obj->setProperty ("ampRelease", tidyFloat (p.ampReleaseMs));
    obj->setProperty ("reverbEnabled", p.reverbEnabled);
    obj->setProperty ("reverbMix", tidyFloat (p.reverbMix));
    obj->setProperty ("reverbSize", tidyFloat (p.reverbSize));
    obj->setProperty ("outputGain", tidyFloat (p.outputGainDb));
    obj->setProperty ("unisonVoices", p.unisonVoices);
    obj->setProperty ("unisonDetune", tidyFloat (p.unisonDetune));
    obj->setProperty ("stereoSpread", tidyFloat (p.stereoSpread));
    obj->setProperty ("midLayerMix", tidyFloat (p.midLayerMix));
    obj->setProperty ("pitchEnvAmount", tidyFloat (p.pitchEnvSemitones));
    obj->setProperty ("pitchEnvDecay", tidyFloat (p.pitchEnvDecayMs));
    obj->setProperty ("lfoRate", tidyFloat (p.lfoRateHz));
    obj->setProperty ("lfoToPitch", tidyFloat (p.lfoToPitchCents));
    obj->setProperty ("lfoToFilter", tidyFloat (p.lfoToFilterOct));
    obj->setProperty ("reverbLowCut", tidyFloat (p.reverbLowCutHz));
    obj->setProperty ("delayEnabled", p.delayEnabled);
    obj->setProperty ("delayDivision", delayDivisionToString (p.delayDivision));
    obj->setProperty ("delayFeedback", tidyFloat (p.delayFeedback));
    obj->setProperty ("delayMix", tidyFloat (p.delayMix));
    obj->setProperty ("sidechainEnabled", p.sidechainEnabled);
    obj->setProperty ("sidechainDepth", tidyFloat (p.sidechainDepth));
    return juce::var (obj);
}

SynthParameters NogSequence::synthParametersFromVar (const juce::var& json)
{
    // Missing keys keep the "Reference Pluck" defaults; values are clamped to the APVTS ranges.
    auto p = SynthParameters::referencePluck();
    if (! json.isObject())
        return p;

    const auto& wave = json["waveform"];
    if (wave.isString())
        p.waveform = wave.toString().equalsIgnoreCase ("square") ? Waveform::square : Waveform::saw;
    else if (wave.isInt() || wave.isInt64() || wave.isDouble())
        p.waveform = static_cast<int> (wave) == 1 ? Waveform::square : Waveform::saw;

    const auto& filter = json["filterType"];
    if (filter.isString())
        p.filterType = filter.toString().equalsIgnoreCase ("svf") ? FilterType::svf : FilterType::ladder;
    else if (filter.isInt() || filter.isInt64() || filter.isDouble())
        p.filterType = static_cast<int> (filter) == 1 ? FilterType::svf : FilterType::ladder;

    p.cutoffHz = readParam (json, "cutoff", p.cutoffHz, 20.0f, 20000.0f);
    p.resonance = readParam (json, "resonance", p.resonance, 0.0f, 0.95f);
    p.filterEnvOctaves = readParam (json, "filterEnvAmount", p.filterEnvOctaves, -4.0f, 6.0f);
    p.velocityToFilter = readParam (json, "velocityToFilter", p.velocityToFilter, 0.0f, 1.0f);
    p.drive = readParam (json, "drive", p.drive, 0.0f, 1.0f);
    p.filterAttackMs = readParam (json, "filterAttack", p.filterAttackMs, 1.0f, 2000.0f);
    p.filterDecayMs = readParam (json, "filterDecay", p.filterDecayMs, 5.0f, 3000.0f);
    p.filterSustain = readParam (json, "filterSustain", p.filterSustain, 0.0f, 1.0f);
    p.filterReleaseMs = readParam (json, "filterRelease", p.filterReleaseMs, 2.0f, 3000.0f);
    p.ampAttackMs = readParam (json, "ampAttack", p.ampAttackMs, 1.0f, 2000.0f);
    p.ampDecayMs = readParam (json, "ampDecay", p.ampDecayMs, 5.0f, 3000.0f);
    p.ampSustain = readParam (json, "ampSustain", p.ampSustain, 0.0f, 1.0f);
    p.ampReleaseMs = readParam (json, "ampRelease", p.ampReleaseMs, 2.0f, 3000.0f);
    p.reverbEnabled = readDouble (json, "reverbEnabled", p.reverbEnabled ? 1.0 : 0.0) >= 0.5;
    p.reverbMix = readParam (json, "reverbMix", p.reverbMix, 0.0f, 1.0f);
    p.reverbSize = readParam (json, "reverbSize", p.reverbSize, 0.0f, 1.0f);
    p.outputGainDb = readParam (json, "outputGain", p.outputGainDb, -60.0f, 6.0f);
    p.unisonVoices = juce::jlimit (1, 7, readInt (json, "unisonVoices", p.unisonVoices));
    p.unisonDetune = readParam (json, "unisonDetune", p.unisonDetune, 0.0f, 1.0f);
    p.stereoSpread = readParam (json, "stereoSpread", p.stereoSpread, 0.0f, 1.0f);
    p.midLayerMix = readParam (json, "midLayerMix", p.midLayerMix, 0.0f, 1.0f);
    p.pitchEnvSemitones = readParam (json, "pitchEnvAmount", p.pitchEnvSemitones, 0.0f, 24.0f);
    p.pitchEnvDecayMs = readParam (json, "pitchEnvDecay", p.pitchEnvDecayMs, 5.0f, 150.0f);
    p.lfoRateHz = readParam (json, "lfoRate", p.lfoRateHz, 0.2f, 15.0f);
    p.lfoToPitchCents = readParam (json, "lfoToPitch", p.lfoToPitchCents, 0.0f, 50.0f);
    p.lfoToFilterOct = readParam (json, "lfoToFilter", p.lfoToFilterOct, 0.0f, 1.5f);
    p.reverbLowCutHz = readParam (json, "reverbLowCut", p.reverbLowCutHz, 20.0f, 1000.0f);
    p.delayEnabled = readDouble (json, "delayEnabled", p.delayEnabled ? 1.0 : 0.0) >= 0.5;
    p.delayDivision = delayDivisionFromVar (json["delayDivision"], p.delayDivision);
    p.delayFeedback = readParam (json, "delayFeedback", p.delayFeedback, 0.0f, 0.85f);
    p.delayMix = readParam (json, "delayMix", p.delayMix, 0.0f, 1.0f);
    p.sidechainEnabled = readDouble (json, "sidechainEnabled", p.sidechainEnabled ? 1.0 : 0.0) >= 0.5;
    p.sidechainDepth = readParam (json, "sidechainDepth", p.sidechainDepth, 0.0f, 0.85f);
    return p;
}

juce::var NogSequence::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("version", kFormatVersion);
    root->setProperty ("bpm", bpm);
    root->setProperty ("timeSigNum", timeSigNum);
    root->setProperty ("timeSigDen", timeSigDen);
    root->setProperty ("lengthBeats", lengthBeats);

    juce::Array<juce::var> noteArray;
    noteArray.ensureStorageAllocated (static_cast<int> (notes.size()));
    for (const auto& n : notes)
    {
        auto* noteObj = new juce::DynamicObject();
        noteObj->setProperty ("pitch", n.pitch);
        noteObj->setProperty ("startBeat", n.startBeat);
        noteObj->setProperty ("durationBeats", n.durationBeats);
        noteObj->setProperty ("velocity", n.velocity);
        noteArray.add (juce::var (noteObj));
    }
    root->setProperty ("notes", noteArray);

    if (synthParameters.has_value())
        root->setProperty ("synthParameters", synthParametersToVar (*synthParameters));

    return juce::var (root);
}

juce::String NogSequence::toJsonString() const
{
    return juce::JSON::toString (toVar(), juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::multiLine));
}

std::optional<NogSequence> NogSequence::fromVar (const juce::var& json, juce::String* errorOut)
{
    auto fail = [errorOut] (const juce::String& msg) -> std::optional<NogSequence>
    {
        if (errorOut != nullptr)
            *errorOut = msg;
        return std::nullopt;
    };

    if (! json.isObject())
        return fail ("Not a .nog document (expected a JSON object).");

    const int fileVersion = readInt (json, "version", kFormatVersion);
    if (fileVersion > kFormatVersion)
        return fail ("Unsupported .nog version " + juce::String (fileVersion)
                     + " (this build reads up to " + juce::String (kFormatVersion) + ").");

    NogSequence seq;
    seq.bpm = readDouble (json, "bpm", kDefaultBpm);
    seq.timeSigNum = readInt (json, "timeSigNum", 4);
    seq.timeSigDen = readInt (json, "timeSigDen", 4);
    seq.lengthBeats = readDouble (json, "lengthBeats", kDefaultLengthBeats);

    const auto& noteArray = json["notes"];
    if (! noteArray.isVoid() && ! noteArray.isArray())
        return fail ("\"notes\" must be an array.");

    if (const auto* arr = noteArray.getArray())
    {
        seq.notes.reserve (static_cast<size_t> (arr->size()));
        for (const auto& item : *arr)
        {
            if (! item.isObject())
                continue;

            NogNote n;
            n.pitch = readInt (item, "pitch", 60);
            n.startBeat = readDouble (item, "startBeat", 0.0);
            n.durationBeats = readDouble (item, "durationBeats", 1.0);
            n.velocity = readDouble (item, "velocity", 0.8);
            seq.notes.push_back (n);
        }
    }

    const auto& params = json["synthParameters"];
    if (params.isObject())
        seq.synthParameters = synthParametersFromVar (params);

    seq.sanitise();
    return seq;
}

std::optional<NogSequence> NogSequence::fromJsonString (const juce::String& text, juce::String* errorOut)
{
    juce::var parsed;
    const auto result = juce::JSON::parse (text, parsed);
    if (result.failed())
    {
        if (errorOut != nullptr)
            *errorOut = "Invalid .nog JSON: " + result.getErrorMessage();
        return std::nullopt;
    }
    return fromVar (parsed, errorOut);
}

bool NogSequence::saveToFile (const juce::File& file, juce::String* errorOut) const
{
    const auto parent = file.getParentDirectory();
    if (! parent.exists() && ! parent.createDirectory())
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to create directory: " + parent.getFullPathName();
        return false;
    }

    if (! file.replaceWithText (toJsonString() + "\n", false, false, "\n"))
    {
        if (errorOut != nullptr)
            *errorOut = "Failed to write .nog file: " + file.getFullPathName();
        return false;
    }
    return true;
}

std::optional<NogSequence> NogSequence::loadFromFile (const juce::File& file, juce::String* errorOut)
{
    if (! file.existsAsFile())
    {
        if (errorOut != nullptr)
            *errorOut = "File not found: " + file.getFullPathName();
        return std::nullopt;
    }
    return fromJsonString (file.loadFileAsString(), errorOut);
}

std::optional<NogSequence> NogSequence::fromMidiFile (const juce::File& midiFileObj, double bpm, juce::String* errorOut)
{
    std::vector<TimedMidiEvent> events;
    double endSeconds = 0.0;
    if (! OfflineWavRenderer::loadMidiEventsFromFile (midiFileObj, events, endSeconds, true, errorOut))
        return std::nullopt;

    double effectiveBpm = bpm;
    if (! (effectiveBpm > 0.0))
    {
        effectiveBpm = 120.0;
        juce::FileInputStream stream (midiFileObj);
        juce::MidiFile midiFile;
        if (stream.openedOk() && midiFile.readFrom (stream))
        {
            juce::MidiMessageSequence tempos;
            midiFile.findAllTempoEvents (tempos);
            if (tempos.getNumEvents() > 0)
            {
                const double secPerQuarter = tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote();
                if (secPerQuarter > 0.0)
                    effectiveBpm = 60.0 / secPerQuarter;
            }
        }
    }

    NogSequence seq;
    seq.bpm = juce::jlimit (kMinBpm, kMaxBpm, effectiveBpm);
    const double beatsPerSecond = seq.bpm / 60.0;

    // Pair note-on/off per pitch (any channel except drums, which the loader already skipped).
    std::array<double, 128> openStart {};
    std::array<double, 128> openVelocity {};
    std::array<bool, 128> isOpen {};

    auto closeNote = [&] (int pitch, double endSec)
    {
        const auto idx = static_cast<size_t> (pitch);
        if (! isOpen[idx])
            return;
        isOpen[idx] = false;

        NogNote n;
        n.pitch = pitch;
        n.startBeat = tidyBeat (openStart[idx] * beatsPerSecond);
        n.durationBeats = std::max (kMinDurationBeats, tidyBeat ((endSec - openStart[idx]) * beatsPerSecond));
        n.velocity = openVelocity[idx];
        seq.notes.push_back (n);
    };

    for (const auto& evt : events)
    {
        const auto& msg = evt.message;
        const int pitch = msg.getNoteNumber();
        if (msg.isNoteOn())
        {
            closeNote (pitch, evt.timeSeconds); // re-trigger closes the previous one
            const auto idx = static_cast<size_t> (pitch);
            isOpen[idx] = true;
            openStart[idx] = evt.timeSeconds;
            openVelocity[idx] = static_cast<double> (msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            closeNote (pitch, evt.timeSeconds);
        }
    }

    for (int pitch = 0; pitch < 128; ++pitch)
        closeNote (pitch, std::max (endSeconds, openStart[static_cast<size_t> (pitch)]));

    const double barBeats = seq.getBeatsPerBar();
    const double lastEnd = std::max (seq.getLastNoteEndBeat(), endSeconds * beatsPerSecond);
    seq.lengthBeats = std::max (1.0, std::ceil (lastEnd / barBeats - 1.0e-6)) * barBeats;

    seq.sanitise();
    return seq;
}

} // namespace nominalgain::plugin
