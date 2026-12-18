#pragma once

namespace nominalgain::dsp
{

enum class Waveform : int
{
    saw = 0,
    square = 1
};

enum class FilterType : int
{
    ladder = 0,
    svf = 1
};

/** Tempo-synced delay time, in quarter-note beats: 1/8 = 0.5, dotted 1/8 (3/16) = 0.75, 1/4 = 1.0. */
enum class DelayDivision : int
{
    eighth = 0,
    dottedEighth = 1,
    quarter = 2
};

constexpr double delayDivisionBeats (DelayDivision division) noexcept
{
    switch (division)
    {
        case DelayDivision::eighth:       return 0.5;
        case DelayDivision::dottedEighth: return 0.75;
        case DelayDivision::quarter:      return 1.0;
    }
    return 0.75;
}

/**
 * Plain POD parameter snapshot passed from host/APVTS into SynthEngine.
 * Keeps pure DSP independent of AudioProcessorValueTreeState and GUI headers.
 * Defaults correspond to the "Reference Pluck" factory preset (PROJECT.md §3–4).
 */
struct SynthParameters
{
    Waveform waveform { Waveform::saw };
    FilterType filterType { FilterType::ladder };

    float cutoffHz { 850.0f };
    float resonance { 0.22f };          // normalized [0, 0.95]
    float filterEnvOctaves { 3.5f };    // signed octaves [-4, +6]
    float velocityToFilter { 0.35f };   // [0, 1]
    float drive { 0.0f };               // [0, 1] post-filter saturation / grit

    // Unison / supersaw stack (per voice). 1 voice + 0 spread = the plain single saw of §3.1.
    int unisonVoices { 1 };             // [1, 7]
    float unisonDetune { 0.0f };        // [0, 1] -> outermost voices at +-50 cents
    float stereoSpread { 0.0f };        // [0, 1] -> outermost voices panned hard L/R
    float midLayerMix { 0.0f };         // [0, 1] square one octave up, for upper-mid bite

    // Pitch envelope (per voice): starts +pitchEnvSemitones above the note at note-on and decays
    // exponentially onto it (time constant pitchEnvDecayMs: ~37 % of the offset left after that time).
    float pitchEnvSemitones { 0.0f };   // [0, 24] semitones; 0 = off
    float pitchEnvDecayMs { 25.0f };    // [5, 150] ms

    // Free-running sine LFO, shared by all voices ("Eiern"): wobbles oscillator pitch and/or filter cutoff.
    float lfoRateHz { 5.5f };           // [0.2, 15] Hz
    float lfoToPitchCents { 0.0f };     // [0, 50] cents peak; 0 = off
    float lfoToFilterOct { 0.0f };      // [0, 1.5] octaves peak; 0 = off

    float filterAttackMs { 1.5f };
    float filterDecayMs { 165.0f };
    float filterSustain { 0.08f };
    float filterReleaseMs { 90.0f };

    float ampAttackMs { 1.5f };
    float ampDecayMs { 240.0f };
    float ampSustain { 0.05f };
    float ampReleaseMs { 85.0f };

    bool reverbEnabled { false };       // off by default: keeps the M2 sound and old saved states unchanged
    float reverbMix { 0.22f };          // [0, 1]
    float reverbSize { 0.55f };         // [0, 1]
    float reverbLowCutHz { 200.0f };    // [20, 1000] high-pass on the wet reverb return

    // Tempo-synced stereo ping-pong delay (feeds into the reverb).
    bool delayEnabled { false };
    DelayDivision delayDivision { DelayDivision::dottedEighth };
    float delayFeedback { 0.35f };      // [0, 0.85]
    float delayMix { 0.25f };           // [0, 1]

    // 4/4 sidechain-style ducking, locked to the beat (quarter notes).
    bool sidechainEnabled { false };
    float sidechainDepth { 0.5f };      // [0, 0.85]

    // Tempo for delay and sidechain. A session value, not part of a sound: presets and the
    // .nog synthParameters don't carry it (the processor sets it from host / pattern / "tempo").
    float tempoBpm { 140.0f };          // [40, 300]

    float outputGainDb { -4.0f };

    static constexpr SynthParameters referencePluck() noexcept
    {
        return {};
    }

    static constexpr SynthParameters openSaw() noexcept
    {
        SynthParameters p;
        p.cutoffHz = 20000.0f;
        p.resonance = 0.0f;
        p.filterEnvOctaves = 0.0f;
        p.velocityToFilter = 0.0f;
        p.ampAttackMs = 2.0f;
        p.ampDecayMs = 50.0f;
        p.ampSustain = 1.0f;
        p.ampReleaseMs = 50.0f;
        p.reverbEnabled = false;
        p.reverbMix = 0.0f;
        p.unisonVoices = 1;
        p.unisonDetune = 0.0f;
        p.stereoSpread = 0.0f;
        p.midLayerMix = 0.0f;
        p.delayEnabled = false;
        p.sidechainEnabled = false;
        p.outputGainDb = -6.0f;
        return p;
    }

    /** §3.2 listening target: 7-voice supersaw, dotted-1/8 ping-pong delay into a bright, low-cut reverb. */
    static constexpr SynthParameters tranceSupersaw() noexcept
    {
        SynthParameters p;
        p.cutoffHz = 1100.0f;
        p.resonance = 0.18f;
        p.filterEnvOctaves = 3.2f;
        p.filterDecayMs = 220.0f;
        p.filterSustain = 0.12f;
        p.ampDecayMs = 320.0f;
        p.ampSustain = 0.10f;
        p.ampReleaseMs = 120.0f;
        p.unisonVoices = 7;
        p.unisonDetune = 0.30f;
        p.stereoSpread = 0.80f;
        p.midLayerMix = 0.20f;
        p.reverbEnabled = true;
        p.reverbMix = 0.25f;
        p.reverbSize = 0.70f;
        p.reverbLowCutHz = 220.0f;
        p.delayEnabled = true;
        p.delayDivision = DelayDivision::dottedEighth;
        p.delayFeedback = 0.38f;
        p.delayMix = 0.28f;
        p.sidechainEnabled = false;
        p.sidechainDepth = 0.5f;
        p.outputGainDb = -2.5f; // level-matched to Reference Pluck on the reference hook (RMS)
        return p;
    }

    /** Direct, grinding pluck: dry/narrow 3-voice tight detune, post-filter drive, sustained gate so note lengths read clearly,
        a short pitch drop at note-on and a subtle sine wobble on pitch and cutoff. */
    static constexpr SynthParameters hardPluck() noexcept
    {
        SynthParameters p;
        p.waveform = Waveform::saw;
        p.filterType = FilterType::ladder;
        p.cutoffHz = 1500.0f;
        p.resonance = 0.35f;
        p.filterEnvOctaves = 3.0f;
        p.velocityToFilter = 0.35f;
        p.drive = 0.55f;
        p.unisonVoices = 3;
        p.unisonDetune = 0.10f;
        p.stereoSpread = 0.12f;
        p.midLayerMix = 0.0f;
        p.pitchEnvSemitones = 2.5f;   // plucked-string "drop" onto the note
        p.pitchEnvDecayMs = 20.0f;
        p.lfoRateHz = 5.5f;           // subtle wobble on pitch and resonant cutoff
        p.lfoToPitchCents = 8.0f;
        p.lfoToFilterOct = 0.12f;
        p.filterAttackMs = 1.5f;
        p.filterDecayMs = 110.0f;
        p.filterSustain = 0.25f;
        p.filterReleaseMs = 35.0f;
        p.ampAttackMs = 1.5f;
        p.ampDecayMs = 180.0f;
        p.ampSustain = 0.45f;
        p.ampReleaseMs = 30.0f;
        p.reverbEnabled = false;
        p.reverbMix = 0.08f;
        p.reverbSize = 0.28f;
        p.reverbLowCutHz = 300.0f;
        p.delayEnabled = false;
        p.sidechainEnabled = false;
        p.outputGainDb = -4.0f;
        return p;
    }

    /** Wide, fully driven 4-voice lead with a slow filter swell (56 ms) and a bright, roomy reverb.
        Set up by the developer in the UI (2026-12-18); modulation off. */
    static constexpr SynthParameters wideDriveLead() noexcept
    {
        SynthParameters p;
        p.waveform = Waveform::saw;
        p.filterType = FilterType::ladder;
        p.cutoffHz = 4920.0f;
        p.resonance = 0.20f;
        p.filterEnvOctaves = 4.75f;
        p.velocityToFilter = 1.0f;
        p.drive = 1.0f;
        p.unisonVoices = 4;
        p.unisonDetune = 0.30f;
        p.stereoSpread = 0.64f;
        p.midLayerMix = 0.23f;
        p.filterAttackMs = 56.0f;
        p.filterDecayMs = 122.0f;
        p.filterSustain = 0.44f;
        p.filterReleaseMs = 161.0f;
        p.ampAttackMs = 5.0f;
        p.ampDecayMs = 180.0f;
        p.ampSustain = 0.45f;
        p.ampReleaseMs = 30.0f;
        p.reverbEnabled = true;
        p.reverbMix = 0.40f;
        p.reverbSize = 0.60f;
        p.reverbLowCutHz = 42.0f;
        p.delayEnabled = false;
        p.delayDivision = DelayDivision::dottedEighth;
        p.delayFeedback = 0.35f;
        p.delayMix = 0.25f;
        p.sidechainEnabled = false;
        p.sidechainDepth = 0.85f;
        p.outputGainDb = -9.5f;
        return p;
    }
};

} // namespace nominalgain::dsp
