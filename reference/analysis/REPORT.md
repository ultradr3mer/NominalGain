# Audio analysis: `2026-11-28 03-11-23.m4a`

Source: OBS recording, AAC 192 kb/s, 48 kHz stereo, **51.5 s**.
All of this comes from signal analysis (librosa, basic-pitch, spectrograms). Claude can't hear audio, so any statement about *what instrument* this is is an educated guess drawn from the pictures and numbers.

## Key facts

| | Value | Confidence |
|---|---|---|
| Tempo | **≈165 BPM** (median kick interval 0.363 s, 165.2 BPM; beat tracker says 166.7) | high: kicks are four-on-the-floor and very regular |
| Key | **G minor** (runner-up: B♭ major, its relative major) | medium-high: the lead and bass both use only G A B♭ C D E♭ F |
| Tuning | slightly flat of A=440, about −15 to −35 cents | medium |
| Loudness | **−20.6 LUFS** integrated, peak −5.6 dBFS, crest 18 dB | high, but it reflects the *capture* level |
| Stereo | L/R correlation 0.73, side about 8 dB below mid: moderately wide, mono-safe | high |
| Genre feel | hardcore / gabber-adjacent: ~165 BPM with a long, distorted, tonal kick tail | interpretation |

**Loudness note:** −20.6 LUFS is very quiet for this style (finished hardcore usually sits around −6 to −4 LUFS). Either the OBS capture level was low or this is an unmastered WIP. Dynamics within the clip are flat apart from the drop (+6 dB).

## Structure

![full](spectrogram_full.png)

| Time | Section | What the data shows |
|---|---|---|
| 0.0–3.3 s | **Intro: lead alone** | Plucky arpeggio, no bass below 120 Hz, nothing else |
| 3.3–14 s | **Bass enters** | Pulsed bass, one hit per beat (~0.25 s on, gated), roots moving G → F → D → E♭. Still no kick |
| 14–20.8 s | **Riser / variation** | Noise swell at 2–8 kHz (≈14–16.5 s), onsets thin out, lead and bass keep going |
| 20.8–26.3 s | **Pre-kick section** | Bass on D / E♭, a quieter stretch |
| **26.3 s** | **Kick enters** | Four-on-the-floor kick, short pitch-sweep tail, plus hats/noise rising |
| 26.3–36 s | **Groove** | Kick + bass + lead, high end climbs steadily (+8 dB at 5 kHz+) |
| 36–38.2 s | **Build / pre-drop** | Bass under 120 Hz is cut (−25 dB at 37 s), a **downward pitch-fall FX** around 37.6–38.2 s, a short gap of near-silence |
| **38.2 s** | **DROP** | Loud, sustained distorted kick, +6 dB RMS. The low band jumps from ~33 to ~43 dB |
| ≈43.7 s | micro-break | Kick skips once |
| 48.4–49.8 s | **Fill / break** | Low end gone; filtered, pitched kick or stab hits sweeping down (a high-passed kick fill) |
| 49.8–51.5 s | **Drop returns** | Same kick + off-beat bursts at 2–3 kHz (hats/claps or a screech), recording ends |

![drop](zoom_drop_36-41s.png)

## Melody (MIDI)

Files:
- `lead_melody_mono.mid`: monophonic top line, my best guess at "the melody"
- `lead_all_notes.mid`: everything basic-pitch found above 250 Hz (polyphonic, noisier)
- `bass_line_mono.mid`, `bass_all_notes.mid`: bass under 220 Hz
- `notes.md`: full note tables with timestamps

**Main hook** (top voice, quarter notes, it repeats almost all the way through):

```
| G4  A4  B♭4 A4 | G4  A4  B♭4 A4 | G4  A4  B♭4 A4 | ... (variation: A4 B♭4 C5 B♭4)
```

Intro (0–3.3 s): `A4 G4 A4 B♭4 C5 B♭4 A4 G4 A4`. It's a neighbour-tone figure that circles around A, between G and C.

Under the top line the spectrogram shows lower arpeggio voices on the 8th notes (~150 / 200 / 300 Hz, roughly D3 / G3 / D4). So the "pluck" is probably an arpeggiated chord, with the melody as its top note.

**Bass roots** (3.3–36 s): G → F → D → E♭, which reads like **i – ♭VII – v – ♭VI in G minor** (Gm – F – Dm – E♭). The exact order and bar lengths are only medium confidence.
**Drop bass:** the kick tail itself is the bass, a sustained tone at **57.8 Hz ≈ A♯1/B♭1 (−14 cents)**. So the kick is tuned to B♭, the third of G minor (or the root if you hear it in B♭ major).

**Reliability:**
- The hook (G-A-B♭-A) is solid. The same 4-note cycle shows up consistently across 150+ detected notes and lines up with the visible harmonics.
- Single wrong notes do appear: a few `B5` and `G#4` entries are artifacts (harmonics or attack noise). Ignore isolated notes that don't fit G minor.
- The middle arpeggio voices aren't cleanly separated. `lead_all_notes.mid` holds them, but they're messy.
- The bass MIDI before 26 s is usable. In the drop it mostly shows the kick tail (A♯1), plus some false F3 hits (harmonics).
- Bar numbers in `notes.md` assume the downbeat is at t=0, so they may be shifted.

## Timbre: likely sound sources (educated guesses, not preset IDs)

**Kick (drop, 38.2 s on)**: ![lowend](zoom_drop_lowend_38-40s.png)
- The pitch sweeps from ~250 Hz down to ~58 Hz in about 0.1 s, then a **sustained, tonal tail at B♭1 that lasts the whole beat** until the next kick. That's the classic hardstyle/hardcore/gabber kick structure: a punchy transient plus a long tuned tail.
- The tail's **3rd harmonic (−18.6 dB) is stronger than the 2nd (−20.7 dB)**. Odd-harmonic dominance means symmetric clipping/distortion, so this is a heavily distorted or overdriven tail, not a clean 808-style sine.
- The waveform in the drop is dense and almost square, which points to a saturated or clipped tail.

**Kick (26–36 s)**: same pitch-sweep shape but a shorter, cleaner tail. It looks like the same kick filtered or with less tail, or a "punchier" intro kick.

**Lead / pluck**: ![intro](zoom_intro_0-4s.png)
- Rich, evenly spaced harmonics up to ~4 kHz with fast decay on every note, so a **bright plucked synth with a saw-like waveform** (short amp envelope, maybe a closing filter envelope).
- No obvious detune smear, so this is probably *not* a big supersaw stack. More like a single or lightly layered saw/square pluck.
- Short vertical streaks on every note up to 4–8 kHz are a sharp attack transient or a layered click/hat.

**Bass (3–36 s)**: ![breakdown](zoom_breakdown_14-20s.png)
- Rectangular blocks at ~65–95 Hz, each with a strong harmonic one octave up, gated hard once per beat. It looks like a **square/saw bass with a hard volume gate or sidechain pump** (a "rolling" pulsed bass), not a sub sine.

**FX**
- 14–16.5 s: broadband noise swell (white-noise riser or sweep).
- 37.6–38.2 s: a falling-pitch sweep with curved descending harmonics. It looks like a pitch-down FX or a "kick roll pitch-down" into the drop.
- 48.4–49.8 s: high-passed, pitched hits sweeping down, likely a filtered kick fill.
- 49.8 s on: off-beat 2–3 kHz bursts. These could be off-beat hats or claps, or a short screech/stab.

**Not seen:** no clear vocal formants, no long pads with slow attack, no hoover-style wide detuned band (a hoover would show a smeared, chorused low-mid mass with pitch bends).

## Frequency balance (whole clip)

| Band | Share of energy |
|---|---|
| Sub 20–60 Hz | 16.7 % |
| Bass 60–250 Hz | 37.1 % |
| Low-mid 250–500 Hz | 11.7 % |
| Mid 500 Hz–2 kHz | 26.1 % |
| High-mid 2–6 kHz | 5.9 % |
| Air 6–20 kHz | 2.3 % |

Bass-heavy, as you'd expect for the style. The top end is fairly dark (spectral centroid ≈3.1 kHz, 95 % roll-off ≈11 kHz). If this is your own track, the 2–6 kHz range is where kick-tail grit and lead presence usually come from, and it's quite low here.

## Files in this folder

- `REPORT.md`: this report
- `spectrogram_full.png`: waveform + log spectrogram + band energy over time, with section boundaries
- `zoom_*.png`: intro, breakdown, kick entry, drop, drop low end (linear Hz), end
- `chroma.png`: pitch-class content over time
- `*.mid`, `notes.md`: melody and bass extraction
- `analysis.json`: raw numbers
- `scripts/`: the Python scripts used, so the analysis can be rerun on other files
