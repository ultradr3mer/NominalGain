# NominalGain

A synthesizer plugin (VST3/LV2) and standalone desktop app for Linux, built with C++ and JUCE. Its first goal is to recreate one specific lead sound: a bright saw pluck taken from a recording.

**Status (2026-12-18):** **pitch envelope + sine LFO** (note-on pitch drop, `LFO → Pitch`, `LFO → Filter`) in a new **Modulation** panel, tuned into **Hard Pluck**; before that post-filter `Drive` and the Hard Pluck preset. Earlier **sound upgrade**: unison/supersaw (1–7 voices, detune, stereo spread, mid layer), tempo-synced stereo ping-pong delay, reverb low-cut and optional 4/4 sidechain ducking, plus the **Trance Supersaw** factory preset. Before that: **chord bar** (Note / Major / Minor triads + Gm–F–Dm–E♭ progression pads) and `.nog` pattern format + **Piano Roll** editor complete (edit, import `.mid`, live playback, Render WAV, `NominalGainRender --nog`), on top of reverb, MIDI file player and the shared `OfflineWavRenderer`. Next step: sound-tuning iteration.

**For agents:** read [PROJECT.md](PROJECT.md) first. It holds the concept, every decision made so far with its reason, scope, architecture, rules, verification approach and open questions. This README only explains *what is where* and how to build and run it.

## Build & Run (Linux Mint / Ubuntu)

### 1. System packages

```bash
sudo apt update && sudo apt install -y \
  build-essential cmake ninja-build git pkg-config \
  libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
  libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev ladspa-sdk
```

(`JUCE_WEB_BROWSER=0` and `JUCE_USE_CURL=0` are set in `CMakeLists.txt`, so WebKit and libcurl dev packages are not required.)

### 2. Configure & Build

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 3
```

The first configure fetches JUCE `8.0.17-security` via CMake `FetchContent` into `build/_deps/`. CMake caps compile/link job pools (`compile=3`, `link=1`) and keeps LTO off by default for responsive dev builds; pass `-DNOMINALGAIN_ENABLE_LTO=ON` when packaging a final release build.

### 3. Build outputs, Tests & Offline Render

After building, the targets live under `build/`:

- **Standalone:** `build/NominalGain_artefacts/Release/Standalone/NominalGain`
- **VST3:** `build/NominalGain_artefacts/Release/VST3/NominalGain.vst3`
- **LV2:** `build/NominalGain_artefacts/Release/LV2/NominalGain.lv2`
- **Offline render CLI:** `build/NominalGainRender`
- **DSP test suite:** `build/NominalGainTests`

Run the standalone app:

```bash
./build/NominalGain_artefacts/Release/Standalone/NominalGain
```

Run the automated DSP test suite:

```bash
ctest --test-dir build --output-on-failure
```

Render a test note or MIDI file offline at 48 kHz (automatically captures amp release + reverb tail unless `--tail` is set):

```bash
./build/NominalGainRender --note 69 --duration 1.0 --out renders/a4.wav
./build/NominalGainRender --midi reference/analysis/lead_melody_mono.mid --reverb on --reverb-mix 0.25 --out renders/lead.wav
```

Render a `.nog` Piano Roll pattern headless. Its embedded `synthParameters` are the base patch unless `--preset` or `--no-nog-patch` is given; any individual flag (e.g. `--cutoff`) still overrides:

```bash
./build/NominalGainRender --nog patterns/hook.nog --out renders/hook.wav
./build/NominalGainRender --nog patterns/hook.nog --no-nog-patch --reverb on --out renders/hook_ref.wav
```

Try the §3.2 supersaw sound, or add FX to any patch (tempo for delay/sidechain: `--bpm`, else the `.nog` BPM, else 140):

```bash
./build/NominalGainRender --preset trance-supersaw --midi reference/analysis/lead_melody_mono.mid --bpm 165 --out renders/lead_supersaw.wav
./build/NominalGainRender --nog patterns/hook.nog --unison 7 --detune 0.3 --spread 0.8 --delay on --delay-div 3/16 --sidechain on --out renders/hook_wide.wav
```

New flags: `--drive <0..1>`, `--pitch-env <0..24>` (semitones), `--pitch-decay <5..150>` (ms), `--lfo-rate <0.2..15>` (Hz), `--lfo-pitch <0..50>` (cents), `--lfo-filter <0..1.5>` (octaves), `--unison <1..7>`, `--detune <0..1>`, `--spread <0..1>`, `--mid-layer <0..1>`, `--reverb-low-cut <hz>`, `--delay <on|off>`, `--delay-div <1/8|3/16|1/4>`, `--delay-feedback <0..0.85>`, `--delay-mix <0..1>`, `--sidechain <on|off>`, `--sidechain-depth <0..0.85>`, `--bpm <40..300>`; `--preset` also accepts `trance-supersaw`, `hard-pluck` and `wide-drive-lead`. `--help` lists everything.

Or click **Render WAV...** directly in the app's MIDI player bar to export the active sequence (a loaded `.mid` or the Piano Roll pattern) using your current live synth settings.

### 4. Sound: presets, unison and FX

The Synth view has two rows of panels: **Oscillator · Filter · Filter Envelope · Amp Envelope & Output** on top, **Modulation · Reverb · Delay · Sidechain & Tempo** below.

- **Presets (header):** pick a sound in the **Preset** dropdown (factory presets, then your own); **Save...** stores the current sound under a name as `~/.config/NominalGain/Presets/<name>.ngpreset` (asks before replacing an existing one). The file is plain JSON, `{ "format": "NominalGainPreset", "version": 1, "name": ..., "synthParameters": { ... } }`, with the same `synthParameters` block as `.nog` (see §6); copy files into that folder to share them. The list is read when the editor opens and after each save. Factory presets: *Reference Pluck* = the measured target of PROJECT.md §3.1 (one dry saw); *Open Saw* = test patch; *Trance Supersaw* = the §3.2 listening target (7 voices, detune 0.30, spread 0.80, dotted-1/8 delay into the reverb); *Hard Pluck* = direct, grinding pluck (3-voice tight detune 0.10, narrow spread 0.12, post-filter `Drive` 0.55, sustained gate, +2.5 st pitch drop over ~20 ms, LFO 5.5 Hz at 8 cents / 0.12 oct, dry: no reverb, no delay). *Wide Drive Lead* = the developer's own patch (4 voices, detune 0.30, spread 0.64, mid layer 0.23, cutoff 4920 Hz, full `Drive`, 56 ms filter swell, reverb 0.40 with 42 Hz low-cut). Presets (factory and user) never change the tempo.
- **Filter:** `Ladder` (24 dB/oct) or `SVF` (12 dB/oct), cutoff, resonance, envelope amount, velocity → filter, and post-filter `Drive` (`tanh` saturation for harmonic grit; faded in over the first 0.1 so it leaves 0 without a level jump).
- **Oscillator:** `Voices` 1–7 detuned copies of the saw, spread symmetrically (outermost ±50 cents at `Detune` 1) and panned across the stereo field by `Spread`; the level is compensated by 1/√N so changing the voice count keeps the loudness. `Mid Layer` adds a square one octave up for upper-mid bite.
- **Modulation:** `Pitch Env` (0–24 semitones) starts each note that far above its pitch and drops onto it exponentially (`Pitch Dec` = time constant, 5–150 ms), like a plucked string. A free-running sine LFO (`LFO Rate` 0.2–15 Hz, shared by all voices) wobbles oscillator pitch (`LFO Pitch`, ± cents) and filter cutoff (`LFO Filter`, ± octaves; the cutoff stays within 20 Hz … 0.45 × sample rate). All depths 0 = off; the other presets leave them off.
- **Reverb:** `Low Cut` (20–1000 Hz, default 200 Hz) is a high-pass on the reverb return only, so the low end stays dry and clean.
- **Delay:** tempo-synced stereo ping-pong (`1/8`, `3/16` = dotted 1/8, `1/4`), feedback and mix. It feeds into the reverb. Switching it off fades its input in 15 ms and lets the echoes ring out.
- **Sidechain:** 4/4 ducking on every quarter note (smooth ~5 ms dip, recovery over half a beat), `Depth` up to 0.85. Applies to dry, delay and reverb.
- **Tempo:** *Auto* uses the host's tempo (and beat position) in a DAW; in the standalone app it uses the Piano Roll pattern's BPM while the pattern is the player's sequence, otherwise the manual `BPM`. *Manual* always uses `BPM`. The panel shows the tempo in use.

### 5. Chord bar

The row above the on-screen keyboard (in both views):

- **CHORDS `Note | Major | Minor`:** in *Major*/*Minor*, a click on the keyboard (or a musical-typing key) plays the root-position triad on that note; drag across the keys to change chords. *Note* plays single notes as before.
- **PROGRESSION `Gm  F  Dm  E♭`:** the reference progression (PROJECT.md §3.1), root position with roots in octave 3 (G3, F3, D3, E♭3). Hold a pad with the mouse, or hold keys `1`–`4`.
- Notes shared by two held chords keep sounding until the last chord releases them.

### 6. Piano Roll & `.nog` patterns

Switch the header toggle from **Synth** to **Piano Roll**. The pattern becomes the player's sequence, so **Play**/**Loop**/**Render WAV...** in the player bar act on it.

- **Toolbar:** `New`, `Open .nog...` (with **Recall patch** on, its saved synth settings are applied too; off = notes only), `Save .nog...` (always embeds the current patch), `Import .mid...` (keeps the file's tempo, skips GM channel 10 drums; e.g. `reference/analysis/lead_melody_mono.mid`), `BPM`, `Bars`, `Snap` (`1/4`, `1/8`, `1/16`, `Off`).
- **Mouse:** click an empty cell to add a note (drag to set its length), drag a note to move it, drag its right edge to resize, Shift-drag or the **Vel** lane for velocity, right-click to delete. Click the key strip to audition a pitch.
- **Keys:** `Delete`/`Backspace` removes the selected note; musical typing keeps working. Wheel scrolls pitch, Shift+wheel scrolls time, Ctrl+wheel zooms time.
- Edits are applied to the running playback without restarting it. The pattern is also stored in the plugin state (DAW projects).

`.nog` is plain JSON; beats are quarter notes:

```json
{
  "version": 1, "bpm": 140.0, "timeSigNum": 4, "timeSigDen": 4, "lengthBeats": 16.0,
  "notes": [ { "pitch": 67, "startBeat": 0.0, "durationBeats": 0.75, "velocity": 0.85 } ],
  "synthParameters": { "waveform": "saw", "filterType": "ladder", "cutoff": 850.0, "reverbEnabled": false }
}
```

`synthParameters` is optional; its keys are the APVTS parameter IDs (`waveform`, `filterType`, `cutoff`, `resonance`, `filterEnvAmount`, `velocityToFilter`, `drive`, `filterAttack/Decay/Sustain/Release`, `ampAttack/Decay/Sustain/Release`, `reverbEnabled`, `reverbMix`, `reverbSize`, `reverbLowCut`, `outputGain`, `unisonVoices`, `unisonDetune`, `stereoSpread`, `midLayerMix`, `pitchEnvAmount`, `pitchEnvDecay`, `lfoRate`, `lfoToPitch`, `lfoToFilter`, `delayEnabled`, `delayDivision` (`"1/8"`, `"3/16"`, `"1/4"`), `delayFeedback`, `delayMix`, `sidechainEnabled`, `sidechainDepth`). The tempo is not part of `synthParameters`: the pattern's own `bpm` drives delay and sidechain. Missing keys fall back to "Reference Pluck"; values are clamped to the parameter ranges. The pattern loops over `lengthBeats`; notes starting at or past it are kept but not played.

Install plugins locally for DAWs:

```bash
mkdir -p ~/.vst3 ~/.lv2
cp -r build/NominalGain_artefacts/Release/VST3/NominalGain.vst3 ~/.vst3/
cp -r build/NominalGain_artefacts/Release/LV2/NominalGain.lv2 ~/.lv2/
```

## File index

### Top level

| Path | What it is | Why it's here |
|---|---|---|
| `README.md` | This file: build instructions, overview and file index | Orientation for humans and agents |
| `.gitignore` | Ignores build output, Python venvs, editor folders, test renders | Keeps the repo clean |
| `build.sh` | Configures (if needed), builds with `-j 3`, and runs `ctest` | One-command build & test |
| `run.sh` | Builds if needed and launches the Standalone app | Avoids typing the deep `build/...` binary path |
| `CMakeLists.txt` | C++20 + JUCE 8 (`8.0.17-security`) CMake build for `NominalGainDSP`, Standalone, VST3, LV2, `NominalGainRender`, and `NominalGainTests` | Single build definition |
| `PROJECT.md` | Project spec: concept, decisions D1–D12, measured & listening sound target, v1 scope, architecture, engineering rules, verification, open questions, milestones | The single source of truth for what to build. Read before coding. |
| `src/dsp/` | Pure DSP, free of GUI/plugin-host includes: `SynthParameters` (patch + factory presets), `PolyBlepOscillator`, `Ladder24Filter`, `Voice` (stereo unison stack + mid layer with pitch envelope / LFO → stereo LPF → drive → ADSRs), `SynthEngine` (8 voices + shared sine LFO, then ping-pong delay → reverb with low-cut → sidechain → gain), `SequenceRenderer` (offline render, tail estimate) | Testable headless core |
| `src/plugin/` | `NominalGainAudioProcessor` (APVTS, factory presets, tempo/beat source for delay + sidechain, owns the Piano Roll pattern), `Chords.h` (triads, progression pads, note ref-counting), `MidiFilePlayer` (lock-free playback of `.mid` or `.nog` sequences, live-edit pointer swap), `PresetFile` (user presets, `.ngpreset` JSON), `NogSequence` (`.nog` JSON format, beat→event conversion, `.mid` import), `OfflineWavRenderer` (24-bit WAV export) | Plugin + standalone audio/MIDI host entry point |
| `patterns/` | `reference_intro_arp.nog` — 165.2 BPM 8th-note intro pattern with varied note lengths and embedded `Hard Pluck` patch (incl. pitch drop and LFO wobble) | Ready-to-load Piano Roll reference pattern |
| `presets/` | User presets (`.ngpreset`) saved from the app (`My Preset`, `My Preset2`: driven saw leads with a strong pitch drop and LFO pitch wobble) | Keeps the developer's own sounds under version control. The app reads `~/.config/NominalGain/Presets`; copy files there to use them |
| `src/ui/` | `NominalGainAudioProcessorEditor` (Synth / Piano Roll view toggle, 2×4 control panels incl. unison, modulation, reverb, delay, sidechain & tempo, MIDI player + Render WAV bar, chord bar, computer-keyboard typing), `ChordKeyboardComponent` (on-screen keyboard that plays triads in chord mode), `PianoRollComponent` (pattern editor) | Plugin + testbench UI |
| `tools/render/` | Offline WAV renderer CLI (`NominalGainRender`) sharing `OfflineWavRenderer`; renders `--note`, `--midi` or `--nog` | Headless rendering for verification |
| `tests/` | Automated JUCE `UnitTest` suite (`SynthEngineTests`, `MidiFilePlayerTests`, `OfflineRenderTests`, `NogSequenceTests`, `ChordTests`, `PresetFileTests`) | Headless DSP, playback, `.nog` format, chords & render verification |
| `reference/` | Everything about the target sound. **Read-only input**: don't modify, and don't put build output here. | The sound the synth is meant to recreate, plus how it was measured |

### `reference/recording/`

| Path | What it is | Why it's here |
|---|---|---|
| `2026-11-28 03-11-23.m4a` | The original recording (51.5 s, OBS capture, AAC 48 kHz stereo) of the track whose lead is the target. Copy; the original stays in `/home/clara/`. | The ground truth. All analysis below is derived from it. |

### `reference/analysis/`: results of the tool-based analysis (2026-11-28)

The analysis was made with Python tools (librosa, basic-pitch, spectrograms), not by listening. Interpretations of instruments are educated guesses; the numbers are measurements.

| Path | What it is | Why it's here |
|---|---|---|
| `REPORT.md` | **Main analysis report:** tempo (≈165 BPM), key (G minor), structure with timestamps, loudness, frequency balance, melody, timbre guesses | Summary of the target sound. Start here. |
| `notes.md` | Tables of every extracted note (time, bar.beat, note, length, confidence) for lead and bass | Detailed note data behind the MIDI files |
| `lead_melody_mono.mid` | **The lead hook as monophonic MIDI** (G4–A4–B♭4–A4 pattern) | Test input for the synth's MIDI file playback; compare renders against the original |
| `lead_all_notes.mid` | All notes detected above 250 Hz, polyphonic and noisier (includes arpeggio voices and artifacts) | Raw material if the arpeggio voices are needed |
| `bass_line_mono.mid` | Bass line, monophonic (roots G → F → D → E♭; in the drop it mostly shows the kick tail) | Context for chord pads and progression |
| `bass_all_notes.mid` | All notes detected below 220 Hz | Raw bass detection |
| `lead_melody_preview.wav` | `lead_melody_mono.mid` rendered with a plain saw: **a crude preview, not the real sound** | Lets you hear the extracted notes in any audio player |
| `bass_line_preview.wav` | `bass_line_mono.mid` rendered with a plain square | Same, for the bass |
| `melody_plus_bass_preview.wav` | Both previews mixed | Same, together |
| `analysis.json` | Raw numbers: loudness, tempo candidates, key candidates, band energies, per-second timeline, section boundaries | Machine-readable data for later comparisons |
| `spectrogram_full.png` | Waveform + log spectrogram + band energy over time for the whole clip, with section boundaries | Visual overview of the structure |
| `zoom_intro_0-4s.png` | Spectrogram of the intro, where **the lead plays alone** | Best picture of the target timbre: saw harmonics, pluck decay |
| `zoom_breakdown_14-20s.png` | Spectrogram 14–20 s: noise riser, pulsed bass, lead | Shows the gated bass and the riser |
| `zoom_drums_enter_25-30s.png` | Spectrogram 25–30 s: kick enters | Kick shape before the drop |
| `zoom_drop_36-41s.png` | Spectrogram 36–41 s: build, pitch-fall FX, drop | Shows the drop structure |
| `zoom_drop_lowend_38-40s.png` | Linear-frequency zoom of the drop's low end | Distorted kick tail tuned to ≈B♭1 (57.8 Hz) |
| `zoom_end_47-51.5s.png` | Spectrogram of the fill and the drop's return | Shows the filtered kick fill |
| `chroma.png` | Pitch-class content over time | Supports the G minor key estimate |

### `reference/analysis/scripts/`: the analysis tools

Python scripts that produced the files above. They're kept so the analysis can be rerun, applied to other tracks, or used to compare the synth's own renders with the reference (see PROJECT.md §7).

| Path | What it does | Usage |
|---|---|---|
| `requirements.txt` | Pinned Python dependencies (Python 3.11; needs `numpy<2` and `setuptools<70` because basic-pitch pulls in TensorFlow) | `uv venv --python 3.11 venv && VIRTUAL_ENV=venv uv pip install -r requirements.txt` (create the venv **outside** the repo or git-ignore it) |
| `analyze.py` | Duration, loudness (LUFS, peak, crest), stereo, tempo, key, frequency bands, per-second timeline, section boundaries; writes `analysis.json`, `spectrogram_full.png`, `chroma.png` | `python analyze.py track.wav OUTDIR` |
| `zoom.py` | Renders the zoomed spectrograms with a beat grid | `python zoom.py track.wav OUTDIR` |
| `melody.py` | Approximates lead/bass stems with filters, runs basic-pitch, writes the `.mid` files and `notes.md` | `python melody.py track.wav OUTDIR WORKDIR` |
| `sections.py` | Note sequence and dominant bass pitch per section | `python sections.py track.wav OUTDIR` |
| `precise.py` | Exact BPM from kick onsets, kick-tail pitch and harmonics, tuning offset | `python precise.py track.wav` |
| `harmonics.py` | Measures the lead's harmonic levels against ideal saw/square, which showed **the lead is a saw** | `python harmonics.py track.wav lead_melody_mono.mid` |
| `render.py` | Renders the mono MIDI files to the preview WAVs | `python render.py OUTDIR` |

All scripts take a WAV, so decode the recording first:
`ffmpeg -i "reference/recording/2026-11-28 03-11-23.m4a" -ar 44100 track.wav`.
Several scripts assume this specific track (section times, 165 BPM, B♭4 notes). Adjust those constants before using them on another track.

## Not in this folder

- The repo is on GitHub (`origin` = `ultradr3mer/NominalGain`, plus an `archive` remote). Changes go through feature branches and pull requests into `main`; ask before pushing.
- The Python venv used for the analysis lived in a temporary folder and isn't part of the project. Recreate it from `requirements.txt`.
