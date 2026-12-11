# NominalGain

A synthesizer plugin (VST3/LV2) and standalone desktop app for Linux, built with C++ and JUCE. Its first goal is to recreate one specific lead sound: a bright saw pluck taken from a recording.

**Status (2026-12-11):** Reverb + MIDI file player + in-app **Render WAV...** & shared `OfflineWavRenderer` complete (including `NominalGainRender` CLI flags for reverb and amp ADSR). Next step: Piano Roll + `.nog` format, then sound-tuning iteration.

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

Or click **Render WAV...** directly in the app's MIDI player bar to export the loaded sequence using your current live synth settings.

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
| `CMakeLists.txt` | C++20 + JUCE 8 (`8.0.17-security`) CMake build for `NominalGainDSP`, Standalone, VST3, LV2, `NominalGainRender`, and `NominalGainTests` | Single build definition |
| `PROJECT.md` | Project spec: concept, decisions D1–D12, measured & listening sound target, v1 scope, architecture, engineering rules, verification, open questions, milestones | The single source of truth for what to build. Read before coding. |
| `src/dsp/` | Pure DSP (`SynthParameters`, `PolyBlepOscillator`, `Ladder24Filter`, `Voice`, `SynthEngine`, `SequenceRenderer`), free of GUI/plugin-host includes | Testable headless core |
| `src/plugin/` | `NominalGainAudioProcessor`, `MidiFilePlayer`, `OfflineWavRenderer` (APVTS, lock-free MIDI playback, 24-bit WAV export) | Plugin + standalone audio/MIDI host entry point |
| `src/ui/` | `NominalGainAudioProcessorEditor` (controls, reverb, MIDI player + Render WAV bar, `MidiKeyboardComponent`, computer-keyboard typing) | Plugin + testbench UI |
| `tools/render/` | Offline WAV renderer CLI (`NominalGainRender`) sharing `OfflineWavRenderer` | Headless MIDI/note rendering for verification |
| `tests/` | Automated JUCE `UnitTest` suite (`SynthEngineTests`, `MidiFilePlayerTests`, `OfflineRenderTests`) | Headless DSP, playback & render verification |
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

- No git remote. The repo is local only; ask before adding a remote or pushing.
- The Python venv used for the analysis lived in a temporary folder and isn't part of the project. Recreate it from `requirements.txt`.
