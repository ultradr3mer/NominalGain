import sys, json
import numpy as np, librosa, librosa.display, soundfile as sf, pyloudnorm as pyln
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt

wav, out = sys.argv[1], sys.argv[2]
y_st, sr = sf.read(wav, always_2d=True)
y_st = y_st.T.astype(np.float32)
y = librosa.to_mono(y_st)
res = {"duration_s": len(y) / sr, "sr": sr}

# Loudness
meter = pyln.Meter(sr)
res["lufs_integrated"] = float(meter.integrated_loudness(y_st.T))
res["peak_dbfs"] = float(20 * np.log10(np.max(np.abs(y_st)) + 1e-12))
rms_all = np.sqrt(np.mean(y ** 2))
res["rms_dbfs"] = float(20 * np.log10(rms_all))
res["crest_db"] = res["peak_dbfs"] - res["rms_dbfs"]
L, R = y_st
res["stereo_corr"] = float(np.corrcoef(L, R)[0, 1])
res["side_to_mid_db"] = float(20 * np.log10(np.std(L - R) / np.std(L + R) + 1e-12))

# Tempo
hop = 512
oenv = librosa.onset.onset_strength(y=y, sr=sr, hop_length=hop)
tempo, beats = librosa.beat.beat_track(onset_envelope=oenv, sr=sr, hop_length=hop)
res["tempo_beat_track"] = float(np.atleast_1d(tempo)[0])
tg = librosa.feature.tempogram(onset_envelope=oenv, sr=sr, hop_length=hop)
ac = np.mean(tg, axis=1); bpms = librosa.tempo_frequencies(tg.shape[0], sr=sr, hop_length=hop)
cand = [(float(bpms[i]), float(ac[i])) for i in np.argsort(ac)[::-1] if 60 < bpms[i] < 260][:6]
res["tempo_candidates"] = cand
bt = librosa.frames_to_time(beats, sr=sr, hop_length=hop)
res["beat_times_first"] = [round(float(t), 3) for t in bt[:8]]
if len(bt) > 4:
    res["tempo_from_beat_intervals"] = float(60 / np.median(np.diff(bt)))

# Key (Krumhansl-Schmuckler on harmonic part)
yh = librosa.effects.harmonic(y, margin=4)
chroma = librosa.feature.chroma_cqt(y=yh, sr=sr)
cm = chroma.mean(axis=1)
maj = np.array([6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88])
mnr = np.array([6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17])
names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
scores = []
for i in range(12):
    scores.append((float(np.corrcoef(cm, np.roll(maj, i))[0, 1]), names[i] + " major"))
    scores.append((float(np.corrcoef(cm, np.roll(mnr, i))[0, 1]), names[i] + " minor"))
scores.sort(reverse=True)
res["key_candidates"] = scores[:4]
res["chroma_profile"] = {n: round(float(v / cm.max()), 2) for n, v in zip(names, cm)}

# Frequency balance
S = np.abs(librosa.stft(y, n_fft=4096, hop_length=1024)) ** 2
f = librosa.fft_frequencies(sr=sr, n_fft=4096)
bands = [("sub 20-60", 20, 60), ("bass 60-250", 60, 250), ("low-mid 250-500", 250, 500),
         ("mid 500-2k", 500, 2000), ("high-mid 2k-6k", 2000, 6000), ("air 6k-20k", 6000, 20000)]
tot = S.sum()
res["band_energy_pct"] = {n: round(float(S[(f >= a) & (f < b)].sum() / tot * 100), 1) for n, a, b in bands}
res["spectral_centroid_hz"] = float(np.mean(librosa.feature.spectral_centroid(y=y, sr=sr)))
res["rolloff95_hz"] = float(np.mean(librosa.feature.spectral_rolloff(y=y, sr=sr, roll_percent=0.95)))

# Per-second timeline: RMS, low-band energy, onset density
sec = int(np.ceil(res["duration_s"]))
tl = []
fr_t = librosa.frames_to_time(np.arange(S.shape[1]), sr=sr, hop_length=1024)
low = S[(f >= 30) & (f < 120)].sum(axis=0)
mid = S[(f >= 300) & (f < 3000)].sum(axis=0)
hi = S[(f >= 5000)].sum(axis=0)
on_t = librosa.frames_to_time(librosa.onset.onset_detect(onset_envelope=oenv, sr=sr, hop_length=hop), sr=sr, hop_length=hop)
for s in range(sec):
    seg = y[s * sr:(s + 1) * sr]
    m = (fr_t >= s) & (fr_t < s + 1)
    tl.append({"t": s, "rms_db": round(float(20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9)), 1),
               "low_db": round(float(10 * np.log10(low[m].mean() + 1e-12)), 1),
               "mid_db": round(float(10 * np.log10(mid[m].mean() + 1e-12)), 1),
               "hi_db": round(float(10 * np.log10(hi[m].mean() + 1e-12)), 1),
               "onsets": int(((on_t >= s) & (on_t < s + 1)).sum())})
res["timeline"] = tl

# Structural boundaries
mfcc = librosa.feature.mfcc(y=y, sr=sr, n_mfcc=20, hop_length=hop)
feat = np.vstack([librosa.util.normalize(mfcc, axis=1), librosa.util.normalize(chroma[:, :mfcc.shape[1]], axis=1)])
bnd = librosa.segment.agglomerative(feat, 6)
res["segment_boundaries_s"] = [round(float(t), 2) for t in librosa.frames_to_time(bnd, sr=sr, hop_length=hop)]

json.dump(res, open(f"{out}/analysis.json", "w"), indent=1)

# ---- Plots ----
def spec(ax, yy, t0=0, fmax=16000):
    D = librosa.amplitude_to_db(np.abs(librosa.stft(yy, n_fft=4096, hop_length=256)), ref=np.max)
    img = librosa.display.specshow(D, sr=sr, hop_length=256, x_axis="time", y_axis="log", ax=ax, cmap="magma", vmin=-80)
    ax.set_ylim(25, fmax)
    return img

fig, axs = plt.subplots(3, 1, figsize=(16, 11), sharex=True, gridspec_kw={"height_ratios": [1, 3, 1]})
t = np.arange(len(y)) / sr
axs[0].plot(t, y, lw=0.3, color="#333"); axs[0].set_title("Waveform"); axs[0].set_ylabel("amp")
img = spec(axs[1], y); axs[1].set_title("Spectrogram (log freq)")
for b in res["segment_boundaries_s"]:
    for a in axs: a.axvline(b, color="cyan", lw=0.8, ls="--")
tt = [d["t"] + 0.5 for d in tl]
axs[2].plot(tt, [d["low_db"] for d in tl], label="low 30-120", color="red")
axs[2].plot(tt, [d["mid_db"] for d in tl], label="mid 300-3k", color="green")
axs[2].plot(tt, [d["hi_db"] for d in tl], label="high 5k+", color="blue")
axs[2].legend(loc="lower right"); axs[2].set_ylabel("band dB"); axs[2].set_xlabel("time (s)")
axs[2].set_xticks(np.arange(0, sec + 1, 2))
plt.tight_layout(); plt.savefig(f"{out}/spectrogram_full.png", dpi=110); plt.close()

# chroma plot
fig, ax = plt.subplots(figsize=(16, 4))
librosa.display.specshow(chroma, sr=sr, x_axis="time", y_axis="chroma", ax=ax, cmap="viridis")
ax.set_title("Chroma (harmonic part)"); plt.tight_layout(); plt.savefig(f"{out}/chroma.png", dpi=100); plt.close()
print(json.dumps({k: v for k, v in res.items() if k != "timeline"}, indent=1))
for d in tl: print(d)
