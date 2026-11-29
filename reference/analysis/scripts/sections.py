import sys, numpy as np, librosa, pretty_midi
from collections import Counter
y, sr = librosa.load(sys.argv[1], sr=None)
out = sys.argv[2]
secs = [(0,3.2),(3.2,14),(14,20.75),(20.75,26.5),(26.5,36),(36,38.2),(38.2,48.4),(48.4,49.8),(49.8,51.5)]
for tag in ("lead","bass"):
    pm = pretty_midi.PrettyMIDI(f"{out}/{tag}_melody_mono.mid" if tag=="lead" else f"{out}/bass_line_mono.mid")
    ns = pm.instruments[0].notes
    print(tag)
    for a,b in secs:
        sel=[n for n in ns if a<=n.start<b]
        seq=" ".join(pretty_midi.note_number_to_name(n.pitch) for n in sel[:16])
        print(f"  {a:5.1f}-{b:5.1f} n={len(sel):3d} {seq}")
S = np.abs(librosa.stft(y, n_fft=16384, hop_length=4096))
f = librosa.fft_frequencies(sr=sr, n_fft=16384); m=(f>30)&(f<200)
t = librosa.frames_to_time(np.arange(S.shape[1]), sr=sr, hop_length=4096)
print("dominant low peak per section:")
for a,b in secs:
    sp=S[m][:, (t>=a)&(t<b)].mean(axis=1); fr=f[m][np.argsort(sp)[::-1][:3]]
    print(f"  {a:5.1f}-{b:5.1f}", [f"{x:.1f}Hz={librosa.hz_to_note(x)}" for x in fr])
