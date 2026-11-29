import sys, numpy as np, librosa, pretty_midi
y, sr = librosa.load(sys.argv[1], sr=None)
pm = pretty_midi.PrettyMIDI(sys.argv[2]); ns = pm.instruments[0].notes
rows=[]
for n in ns:
    if n.start > 26 or pretty_midi.note_number_to_name(n.pitch) not in ("A#4",): continue
    a, b = n.start + 0.03, min(n.end, n.start + 0.25)
    seg = y[int(a*sr):int(b*sr)]
    if len(seg) < 2048: continue
    seg = np.pad(seg*np.hanning(len(seg)), (0, 65536-len(seg)))
    F = np.abs(np.fft.rfft(seg)); f = np.fft.rfftfreq(65536, 1/sr)
    f0g = pretty_midi.note_number_to_hz(n.pitch) * 2**(-0.3/12)
    m = (f > f0g*0.97) & (f < f0g*1.03); f0 = f[m][np.argmax(F[m])]
    h = []
    for k in range(1, 9):
        mm = (f > f0*k*0.985) & (f < f0*k*1.015); h.append(F[mm].max())
    rows.append(20*np.log10(np.array(h)/h[0]))
r = np.median(rows, axis=0)
print(f"A#4 notes measured: {len(rows)}; f0 ~ {f0:.1f} Hz")
print("harmonic level vs fundamental (dB), median:")
for k, v in enumerate(r, 1): print(f"  h{k}: {v:6.1f}   saw ideal {20*np.log10(1/k):6.1f}   square ideal {'%6.1f'%(20*np.log10(1/k)) if k%2 else '  -inf'}")
print("even avg %.1f dB, odd(3,5,7) avg %.1f dB" % (np.mean(r[[1,3,5,7]]), np.mean(r[[2,4,6]])))
