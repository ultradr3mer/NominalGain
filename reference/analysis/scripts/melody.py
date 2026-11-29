import sys, logging
logging.disable(logging.WARNING)
import numpy as np, librosa, soundfile as sf, scipy.signal as ss
from basic_pitch.inference import predict
from basic_pitch import ICASSP_2022_MODEL_PATH
import pretty_midi

wav, out, work = sys.argv[1], sys.argv[2], sys.argv[3]
y, sr = librosa.load(wav, sr=None, mono=True)
# lead stem approximation: harmonic part, high-passed at 250 Hz
yh = librosa.effects.harmonic(y, margin=3)
sos = ss.butter(6, 250, "highpass", fs=sr, output="sos")
lead = ss.sosfiltfilt(sos, yh)
sf.write(f"{work}/lead_hp.wav", lead / np.max(np.abs(lead)) * 0.9, sr)
sos2 = ss.butter(6, 200, "lowpass", fs=sr, output="sos")
bass = ss.sosfiltfilt(sos2, yh)
sf.write(f"{work}/bass_lp.wav", bass / np.max(np.abs(bass)) * 0.9, sr)

BPM = 166.7
def run(path, tag, minf, maxf, onset=0.5, frame=0.3):
    _, midi, notes = predict(path, ICASSP_2022_MODEL_PATH, onset_threshold=onset, frame_threshold=frame,
                             minimum_note_length=60, minimum_frequency=minf, maximum_frequency=maxf,
                             multiple_pitch_bends=False, melodia_trick=True, midi_tempo=BPM)
    midi.write(f"{out}/{tag}_all_notes.mid")
    return sorted(notes, key=lambda n: (n[0], -n[2]))

def mono_line(notes):
    # keep the highest-pitched note per onset cluster (skyline) -> monophonic lead guess
    line = []
    for s, e, p, a, _ in notes:
        if line and abs(s - line[-1][0]) < 0.05:
            if p > line[-1][2]: line[-1] = (s, e, p, a)
            continue
        line.append((s, e, p, a))
    # trim overlaps
    res = []
    for i, (s, e, p, a) in enumerate(line):
        if i + 1 < len(line): e = min(e, line[i + 1][0])
        res.append((s, e, p, a))
    return res

def write_mono(line, path, program):
    pm = pretty_midi.PrettyMIDI(initial_tempo=BPM)
    inst = pretty_midi.Instrument(program=program)
    for s, e, p, a in line:
        inst.notes.append(pretty_midi.Note(velocity=int(40 + 80 * min(1, a)), pitch=int(p), start=s, end=e))
    pm.instruments.append(inst); pm.write(path)

lead_notes = run(f"{work}/lead_hp.wav", "lead", 250, 3000)
bass_notes = run(f"{work}/bass_lp.wav", "bass", 30, 220, onset=0.4)
lead_line = mono_line(lead_notes)
bass_line = mono_line([(s, e, -p, a, b) for s, e, p, a, b in bass_notes])  # lowest note per onset
bass_line = [(s, e, -p, a) for s, e, p, a in bass_line]
write_mono(lead_line, f"{out}/lead_melody_mono.mid", 81)
write_mono(bass_line, f"{out}/bass_line_mono.mid", 38)

beat = 60 / BPM
def fmt(line, f, title):
    f.write(f"## {title}\n\n| time s | bar.beat (4/4 @ {BPM}) | note | len (beats) | conf |\n|---|---|---|---|---|\n")
    for s, e, p, a in line:
        b = s / beat
        f.write(f"| {s:6.2f} | {int(b // 4) + 1}.{b % 4 + 1:.2f} | {pretty_midi.note_number_to_name(int(p))} | {(e - s) / beat:.2f} | {a:.2f} |\n")
    f.write("\n")

with open(f"{out}/notes.md", "w") as f:
    f.write("# Extracted notes (automatic, basic-pitch)\n\nBar numbers assume beat 1 at t=0, so they may be shifted relative to the real downbeat.\n\n")
    fmt(lead_line, f, "Lead / upper line (skyline of notes above 250 Hz)")
    fmt(bass_line, f, "Bass line (lowest note below 220 Hz)")

from collections import Counter
for tag, line in (("lead", lead_line), ("bass", bass_line)):
    pc = Counter(pretty_midi.note_number_to_name(int(p))[:-1] for _, _, p, _ in line)
    print(tag, len(line), "notes; pitch classes:", pc.most_common())
print("LEAD first 40:")
for s, e, p, a in lead_line[:40]:
    print(f"{s:6.2f} {pretty_midi.note_number_to_name(int(p)):4s} {(e-s)/beat:.2f}b {a:.2f}")
print("BASS first 30:")
for s, e, p, a in bass_line[:30]:
    print(f"{s:6.2f} {pretty_midi.note_number_to_name(int(p)):4s} {(e-s)/beat:.2f}b {a:.2f}")
