# PROJECT.md: NominalGain

A small, clean **synthesizer plugin + standalone desktop app** for Linux, built to recreate one specific lead sound: a bright saw pluck from a hardcore/gabber track. It's also a first, tidy step into audio plugin development.

This file records the concept, the decisions made so far and their reasons, and the open questions. **Read it fully before writing code.** Where something is marked *open*, don't decide it silently: either ask, or pick the stated default and write down that you did.

---

## 1. Concept

- **What it is:** a subtractive "virtual analog" synth (oscillator → resonant low-pass filter → envelopes → reverb), playable from an on-screen keyboard, the computer keyboard, chord buttons and MIDI.
- **One codebase, one build** produces:
  1. a **plugin** (VST3, plus LV2) that any DAW can load, and
  2. a **standalone desktop app** of the same synth with a virtual keyboard: the testbench.
- **Sound target:** the lead in `reference/` (see §3). The first milestone is "it plays and sounds like a plausible version of that pluck", not a feature-rich synth.
- **Feel:** the developer comes from Blender / Visual Studio and dislikes cluttered, dated music-software UIs. The UI should be **tidy, modern and calm**: few controls, clear grouping, everything in its place. Big knob walls are explicitly unwanted.

## 2. Decisions (and why)

| # | Decision | Why |
|---|---|---|
| D1 | **C++ (C++20) with JUCE**, built with **CMake** | JUCE is the industry standard for plugins and already ships most of the needed parts: plugin wrappers, standalone app wrapper with audio and MIDI device setup, `MidiKeyboardComponent`, `juce::dsp` oscillators and filters (`LadderFilter`, `StateVariableTPTFilter`), `juce::ADSR`, `juce::Reverb`. Agents know it well. |
| D2 | **One language, one pipeline.** No mixed Rust/C++ setup. | Avoids two build systems and two toolchains. Rust (nih-plug) + GPUI was considered and **postponed** (see §8). |
| D3 | **Plugin formats: VST3 + Standalone + LV2.** CLAP is optional/later (via `clap-juce-extensions`). | VST3 for DAW compatibility, Standalone as the testbench, LV2 because it's native on Linux. |
| D4 | **The testbench is JUCE's standalone build of the same plugin**, not a separate host app | Same code path as the plugin, no plugin-hosting code needed. The plugin editor *is* the testbench UI. |
| D5 | **Native, GPU-friendly UI, no browser, no WebView, no Electron.** | Responsiveness and tidiness. (Audio latency itself is set by the audio buffer size, not the UI. Native is still preferred.) Turn off JUCE's web browser and curl modules (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`) so no WebKit dependency is needed. Using JUCE's OpenGL context for rendering is allowed but not required for v1. |
| D6 | **Reverb lives inside the plugin**, as a parameter with an on/off toggle placed next to the keyboard. | Settled scope: no external effects chain. |
| D7 | **Mobile layout dropped.** | Not a goal. Just keep UI state separate from DSP so layouts can change later. |
| D8 | **Target OS: Linux Mint** (X11 first, should not break on Wayland/XWayland). Audio through ALSA/JACK/PipeWire via JUCE's device manager. | Developer's machine. |
| D9 | **Polyphonic engine** (default 8 voices, voice stealing) | The reference is a monophonic top line over an arpeggio, and chord buttons need several voices. |
| D10 | **Tuning: standard A = 440 Hz.** | The reference measures roughly 15–35 cents flat, probably a recording or pitch artifact. Don't copy it. |
| D11 | **Third-party plugin hosting is out of scope for v1.** | Keeps v1 finishable. Possible later milestone. |
| D12 | **Project name: NominalGain**, folder `/home/clara/source/NominalGain` | Chosen by the developer. |
| D13 | **`.nog` pattern format + Piano Roll** (2026-12-13): plain JSON via `juce::JSON` (beats = quarter notes, loop over `lengthBeats`, optional `synthParameters` keyed by APVTS IDs). Defaults chosen by the agent: *Save* always embeds the current patch; *Open* recalls it only while **Recall patch** is on (default on); *Import .mid* keeps the file's tempo; the pattern also lives in the plugin state. | Editable patterns for testing the sound without a DAW, still with no extra libraries (§6.6). The defaults are easy to change if the developer prefers otherwise. |
| D15 | **Unison/supersaw, stereo delay, reverb low-cut, sidechain** (2026-12-13), after a listening comparison found the single mono saw too narrow and the FX missing (§3.2). Choices made by the agent: **"Reference Pluck" stays unchanged** (the measured §3.1 target: 1 voice, dry, mono) and the §3.2 sound is a third factory preset **"Trance Supersaw"**; unison 1–7 voices, detune up to ±50 cents, equal-power panning, 1/√N level compensation, deterministic spread start phases; mid layer = square one octave up; ping-pong delay (1/8, 3/16, 1/4, max 2 s) feeding the reverb; reverb low-cut is a 12 dB/oct high-pass on the wet return (default 200 Hz) and damping went 0.40 → 0.30; sidechain = smooth 5 ms dip + half-beat recovery, applied after delay and reverb. **Tempo** is a session setting, not part of a sound: presets and `.nog` `synthParameters` don't carry it. Source *Auto* = host BPM/PPQ, else the Piano Roll pattern's BPM while it is the player's sequence, else the manual `tempo`; *Manual* = `tempo`. | Resolves Open Question 12 for the sound engine: both targets are one click away, and the measured pluck and all its tests stay exactly as before. |
| D16 | **Drive, Hard Pluck, pitch envelope + sine LFO** (2026-12-18), from listening to the isolated target clip: each pluck starts slightly sharp and drops onto the pitch, and there is a subtle sine wobble on pitch / resonant cutoff. Choices made by the agent: post-filter `tanh` **Drive** (crossfaded in over 0–0.1 so leaving 0 is continuous); per-voice **pitch envelope** = exponential decay from +N semitones (time constant `pitchEnvDecay`), applied per 16-sample sub-block to all unison oscillators and the mid layer; **one free-running sine LFO** shared by all voices (not retriggered per note), modulating pitch (cents) and cutoff (octaves). Fixed routings, not a modulation matrix. All depths default to 0, so Reference Pluck, Open Saw and Trance Supersaw render bit-identically; only **Hard Pluck** (4th factory preset) uses them. The UI merges Sidechain + Tempo into one panel to make room for a Modulation panel. | Matches the listening feedback with the smallest set of controls; existing presets and their tests stay unchanged. |
| D17 | **User presets + "Wide Drive Lead"** (2026-12-18), on the developer's request: their own UI patch became the 5th factory preset; the header's preset buttons became one **Preset** dropdown (factory, then user) plus **Save...**. Choices made by the agent: one JSON file per preset (`.ngpreset`, `synthParameters` = the `.nog` block, so no second parameter mapping) in `~/.config/NominalGain/Presets` (JUCE `userApplicationDataDirectory`); file name = sanitised preset name; replacing asks first; no delete/rename in the UI yet (use the file manager). This goes slightly past §4's "no preset management beyond the factory default", at the developer's request. | Lets the developer keep sounds found by ear without code changes; reuses the tested `.nog` mapping. |
| D14 | **Chord bar** (2026-12-13): `Note | Major | Minor` mode for keyboard clicks and musical typing (root-position triads); progression pads Gm, F, Dm, E♭ in root position with roots in octave 3 (G3, F3, D3, E♭3), held by mouse or keys `1`–`4`. Voicings chosen by the agent. | Simplest voicing that stays in the keyboard range and in G minor; inversions/voice leading can come later if the developer wants them. |

## 3. Sound target

### 3.1 Tool-based signal analysis (`reference/analysis/REPORT.md`, 2026-11-28)

The reference recording `reference/recording/2026-11-28 03-11-23.m4a` was analyzed with Python tools (librosa, basic-pitch, spectrograms). The full report is in `reference/analysis/REPORT.md`. The parts that matter for the synth:

- **Oscillator: saw wave.** Measured harmonic levels relative to the fundamental: h2 −5.5 dB, h3 −8.4 dB, h4 −13.2 dB. That's almost exactly an ideal saw (−6 / −9.5 / −12). Even harmonics are present, so it is **not** a square, and not a sine. A square/pulse option is fine as a second waveform, but the **default is saw**.
- **Filter: resonant low-pass.** Above the 4th harmonic the overtones fall off faster than a raw saw (h6–h8 about 5–7 dB below ideal), so a low-pass filter is at work.
- **Filter envelope:** fast attack, fast decay, low sustain, modulating the cutoff. This gives each note its "snap". It's the defining part of the sound.
- **Amp envelope:** fast attack, short-to-medium decay, low or zero sustain, short release. A pluck.
- **Single oscillator, no obvious supersaw/detune smear.** A slight 2-voice detune option is allowed but off by default.
- **Musical context (for testing and presets):**
  - Key **G minor**, tempo **≈165 BPM**.
  - Lead hook: quarter notes **G4 – A4 – B♭4 – A4**, repeating (3 pitches, 4-step low-mid-high-mid pattern). Variation: A4 – B♭4 – C5 – B♭4.
  - Under it, an 8th-note arpeggio, roughly D3 / G3 / D4.
  - Bass roots: G → F → D → E♭ (Gm – F – Dm – E♭).
- **Out of scope for the sound:** the distorted hardcore kick, bass, drums and FX in the reference. Only the lead pluck is the target.

Reference files: the original recording is `reference/recording/2026-11-28 03-11-23.m4a`. Everything derived from it is in `reference/analysis/`: `REPORT.md`, `notes.md`, `lead_melody_mono.mid` (extracted hook), `bass_line_mono.mid`, `lead_melody_preview.wav` (a crude saw render of the MIDI, **not** the real sound), `spectrogram_full.png`, `zoom_intro_0-4s.png` (the lead alone) and more. `README.md` has the full index.

### 3.2 Listening-based audio analysis (Antigravity session, 2026-11-28)

A separate direct listening analysis (Antigravity session `3177a78a`) identified a classic **2000s/2010s Uplifting-Trance / Hands-Up / Eurodance** VST architecture (comparable to Sylenth1, reFX Nexus, Access Virus TI, Reveal Sound Spire):

- **Synth Engine (per voice):**
  - **Supersaw oscillator stack:** 5–7 detuned sawtooth oscillators (~15–35 % detune) with wide stereo unison spread, optionally layered with an octave-higher voice or a nasal square/pulse mid layer for upper-mid bite.
  - **Per-note resonant low-pass filter (SVF / Biquad, 12 or 24 dB/oct):** strong cutoff sweep from the intro into the breakdown/drop, plus slight resonance.
  - **Fast Filter-ADSR:** `Attack` ~0–5 ms, `Decay` ~150–300 ms, reduced `Sustain`, giving every note a bright transient pluck without blurring fast sequences.
  - **Amp-ADSR:** short attack, precise release (~50–150 ms) to leave room for delay and reverb tails.
- **FX Bus:**
  - **Tempo-synced stereo delay** (e.g. dotted 1/8 or 3/16) filling gaps between melody notes.
  - **Bright reverb** (~1.5–2.5 s tail) with a low-cut filter to keep the low end clean.
  - **4/4 Sidechain-Ducking / Envelope-Shaper:** pumps lead, pads, and reverb in quarter-note sync with the kick from the drop onward.
- **Musical & Arrangement Context (from the listening analysis):**
  - **Tempo:** ~138–142 BPM in 4/4 (Four-on-the-Floor kick, offbeat hi-hats, claps on 2 & 4, offbeat/rolling bass).
  - **Harmony:** classic 4-bar minor cadence **`i – ♭VI – ♭III – ♭VII`** (e.g. Dm–B♭–F–C or Am–F–C–G), repeating as an 8-bar question/answer phrase.
  - **Melody:** driving 8th/16th-note arpeggio movement over chord tones + minor-scale passing tones, using immediate 1–2-bar motif repetition/sequencing.

*(Note: §3.1 and §3.2 differ on tempo, cadence, and unison width—§3.1 measured ~165 BPM and `Gm – F – Dm – E♭` from `reference/recording/2026-11-28 03-11-23.m4a`, whereas §3.2 comes from the listening analysis at ~138–142 BPM and `i – ♭VI – ♭III – ♭VII`. See Open Questions §9.12 on how to reconcile both in the synth scope.)*

## 4. Scope of v1

### Synth engine (plugin)
- Oscillator: saw (default), square/pulse. Anti-aliased (PolyBLEP or equivalent). **No naive aliasing saw.**
- Resonant low-pass filter (ladder or state-variable): cutoff, resonance.
- Filter envelope (ADSR) with an **envelope amount** parameter routed to cutoff.
- Amp envelope (ADSR).
- Reverb: on/off, mix, size. Switching it on/off must not click: crossfade, and let the tail ring out naturally rather than cut it.
- Output gain.
- Polyphony 8 voices, voice stealing, velocity → amp (and optionally → filter env amount).
- A **default preset "Reference Pluck"** that approximates §3. Keep it as a factory default so the target sound is one click away.

### Standalone testbench UI (= plugin editor)
- On-screen piano keyboard (mouse playable; JUCE `MidiKeyboardComponent` is fine).
- **Computer keyboard playing** in the common "musical typing" layout (A W S E D F T G Y H U J K …, Z/X octave down/up).
- **Chord buttons:** play a major or minor triad on the clicked key. Plus four fixed chord pads for the reference progression (Gm, F, Dm, E♭).
- **Reverb toggle placed prominently right next to the keyboard.**
- A small, tidy control section: waveform, cutoff, resonance, filter env amount + ADSR, amp ADSR, reverb mix/size, gain. Group clearly. Use a custom LookAndFeel for a clean, flat, modern look, not default JUCE.
- **MIDI input** from hardware controllers (the standalone wrapper's device settings cover this).
- **MIDI file playback:** load a `.mid` file (e.g. `reference/analysis/lead_melody_mono.mid`) and play it through the synth, with play/stop and loop. This is the main way to compare against the reference.

### Not in v1
Sample browser, preset cloud or preset management beyond the factory default, modulation matrix, arpeggiator, drum sounds, third-party plugin hosting, mobile layout, AU (macOS).

## 5. Architecture

```
NominalGain/
  CMakeLists.txt          # JUCE pinned via FetchContent (or a git submodule) to a specific JUCE 8 release tag
  PROJECT.md
  README.md               # file index
  reference/              # original recording + analysis of the target sound (read-only input)
  src/
    dsp/                  # pure DSP: Voice, Oscillator, Filter, Envelope wrapper, Reverb wrapper, SynthEngine
                          # no JUCE GUI includes; testable without a window
    plugin/               # AudioProcessor, parameters (AudioProcessorValueTreeState), MIDI file player
    ui/                   # Editor, LookAndFeel, keyboard + chord bar, control panels
  tools/
    render/               # CLI: render a MIDI file through SynthEngine to WAV, offline (for tests)
  tests/                  # unit + render tests
```

- Parameters go through `AudioProcessorValueTreeState`. The UI never touches DSP objects directly.
- The MIDI file player schedules events into the audio thread's MIDI buffer sample-accurately. It doesn't call DSP from the UI thread.

## 6. Engineering rules

1. **Real-time safety:** in `processBlock`, no heap allocation, no locks, no file/console I/O, no UI calls. Pre-allocate in `prepareToPlay`. Use atomics or lock-free FIFOs between threads.
2. **Smooth every user-facing parameter** (`juce::SmoothedValue` or similar). No zipper noise.
3. **Denormal protection** (`juce::ScopedNoDenormals`). Never hardcode the sample rate: support 44.1/48/96 kHz.
4. **Keep DSP independent of the GUI** so it can be tested headless.
5. **Build one vertical slice first:** CMake configures → standalone opens → clicking a key makes a filtered saw pluck → reverb toggle works. Only then add the rest.
6. **No bloat.** No extra frameworks beyond JUCE (and a test framework such as Catch2, or JUCE's own `UnitTest`).
7. **Ask before any `sudo` or system-wide installs.** List the exact packages first. Don't put launchers on the desktop.
8. Document exact build and run steps in `README.md`: apt packages, CMake commands, where the `.vst3` / `.lv2` / standalone binary end up, and how to install the plugin to `~/.vst3` / `~/.lv2`.

Likely Linux Mint build dependencies (verify against current JUCE docs):
`build-essential cmake git pkg-config libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev ladspa-sdk`
(WebKit and curl aren't needed if D5's flags are set.)

## 7. Verification: the agent can't listen

Neither the coding agent nor its reviewers can hear audio. "Sounds good" can't be an acceptance criterion. Instead:

- **Offline render tool** (`tools/render`) renders a MIDI file (and single test notes/chords) through `SynthEngine` to WAV at 48 kHz.
- **Automated tests on renders:**
  - no NaN/Inf, peak below 0 dBFS, no DC offset
  - correct pitch (fundamental of A4 = 440 Hz ± 1 Hz)
  - **no clicks** at note-on/note-off and when toggling reverb (no sample-to-sample jump above a threshold)
  - **saw check:** with the filter fully open, harmonics 2–4 within ±2 dB of 1/k
  - **filter envelope check:** spectral centroid falls clearly within the first ~100 ms of a note
  - reverb on vs off: the tail after note-off is longer with reverb on
  - unison: spread voices give L ≠ R, 1 vs 7 voices within 3 dB RMS; pitch envelope: 0–15 ms sharper than the steady state; LFO: smooth pitch/level wobble without clicks, zero depth bit-identical; delay: echoes at the tempo-synced time (L, then R), switching off lets the tail ring out without a click; sidechain: gain dips at each beat onset and recovers by mid-beat, with no per-sample jumps
- **Comparison with the reference:** render `reference/analysis/lead_melody_mono.mid` with the "Reference Pluck" preset. The Python analysis scripts are in `reference/analysis/scripts/` (librosa-based). Recreate a venv from `requirements.txt` there, outside the repo or git-ignored. Comparing harmonic slopes and per-note decay against the original is a good tuning loop. Optional for v1, but encouraged.
- The human listens at the end of each milestone and gives feedback. That's the real sound check.

## 8. Postponed / later

- **Rust rewrite or second UI with GPUI** (Zed's GPU UI framework) and **nih-plug**. Attractive for developer experience, but fewer ready-made DSP parts, and embedding GPUI inside a host-provided plugin window is unproven. Revisit after v1.
- **CLAP** format via `clap-juce-extensions`.
- **Hosting third-party plugins** (CLAP first) inside the app, e.g. to compare against free Linux synths **Surge XT** or **Vital**, which can both make this kind of pluck. Their plugin windows would open as separate floating windows.
- Arpeggiator / step pattern (the reference is an 8th-note arpeggio), `i–♭VI–♭III–♭VII` chord pads (§3.2), more presets. (Unison/supersaw, tempo-synced stereo delay and 4/4 sidechain ducking were added in D15.)

## 9. Open questions

1. ~~Project name~~: decided, **NominalGain** (D12).
2. **Licence.** JUCE is dual-licensed (AGPLv3 or commercial, with a free tier for small or hobby use; check current terms). This only matters if the plugin will be published or sold. Decide before any release.
3. **JUCE source:** CMake `FetchContent` pinned to a release tag (default) vs a git submodule.
4. **Filter type:** Moog-style ladder (`juce::dsp::LadderFilter`) vs state-variable / biquad (`StateVariableTPTFilter`, as identified in §3.2). Default: ladder (or `StateVariableTPTFilter` if choosing §3.2's SVF path); offering a 12/24 dB SVF + ladder switch is cheap.
5. **Reverb quality:** `juce::Reverb` (Freeverb-style, simple, default) vs something better later (with optional low-cut as noted in §3.2).
6. **UI look:** flat dark theme by default? Knobs vs horizontal sliders? Blender-like panels? The developer wants "tidy". A short mock or screenshot should be shown before polishing.
7. **GPU rendering:** use JUCE's OpenGL context from the start, or only if the UI feels slow? Default: start without, measure, add if needed.
8. **Which DAW for plugin testing** on Linux: Reaper, Bitwig, Ardour or Carla? (Not installed yet as far as known.) The standalone build is enough for v1.
9. **Velocity → filter:** should harder notes also open the filter more? Default: yes, with a modest amount.
10. **Hardware MIDI keyboard:** does the developer have one to test with? If not, the computer keyboard + on-screen keys are the primary inputs.
11. ~~Repository~~: decided. Git repo, branch `main`, initialized 2026-11-29; now on GitHub (`origin` = `ultradr3mer/NominalGain`, plus `archive`). Work lands via feature branches and pull requests into `main`; **don't push or change remotes without asking.**
12. **v1 scope vs. §3.2 Trance/Hands-Up architecture:** *(sound engine part decided in D15: supersaw, delay, low-cut reverb and sidechain exist, "Reference Pluck" stays the §3.1 sound, "Trance Supersaw" is the §3.2 sound. Still open: `i–♭VI–♭III–♭VII` pads and the tempo question.)* keep v1 minimal as written in §4 (single anti-aliased saw/square + LPF + Reverb only, Gm–F–Dm–E♭ chord pads, then add Supersaw, Tempo-Stereo-Delay, and Sidechain-Ducking in a post-v1 milestone), OR include Supersaw (5–7 voices + detune/spread), SVF/Biquad LPF, Tempo-Stereo-Delay, Sidechain-Ducking, and `i–bVI–bIII–bVII` pads directly in v1 (e.g. M2/M3)? Default per §1/§6.5: keep M0–M1 minimal vertical slice first, then decide before M2/M3.

## 10. Milestones

1. **M0 – Skeleton:** CMake + JUCE builds VST3, LV2 and Standalone on Linux Mint. The window opens. README with build steps.
2. **M1 – First sound:** saw (anti-aliased) → ladder LPF → amp ADSR, polyphonic. Mouse and computer keyboard play it. Render tool + basic tests (no NaN, pitch, no clicks).
3. **M2 – The pluck:** filter envelope + amount, "Reference Pluck" preset, saw check and filter-envelope check pass.
4. **M3 – Testbench:** reverb with click-free toggle next to the keyboard, chord buttons + progression pads, MIDI file playback of the reference hook.
5. **M4 – Tidy UI:** custom LookAndFeel and clean layout. The human reviews the look.
6. **M5 – In a DAW:** load the VST3/LV2 in a Linux DAW and confirm parameters and automation work.
