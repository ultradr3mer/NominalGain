import sys
import numpy as np, librosa, librosa.display, soundfile as sf
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt

wav, out = sys.argv[1], sys.argv[2]
y, sr = librosa.load(wav, sr=None, mono=True)
bpm = 166.7
beat = 60 / bpm

def zoom(name, t0, t1, fmin=25, fmax=16000, scale="log", nfft=4096, hop=128):
    seg = y[int(t0 * sr):int(t1 * sr)]
    D = librosa.amplitude_to_db(np.abs(librosa.stft(seg, n_fft=nfft, hop_length=hop)), ref=np.max)
    fig, axs = plt.subplots(2, 1, figsize=(16, 9), sharex=True, gridspec_kw={"height_ratios": [1, 4]})
    t = np.arange(len(seg)) / sr + t0
    axs[0].plot(t, seg, lw=0.4, color="#333"); axs[0].set_xlim(t0, t1)
    librosa.display.specshow(D, sr=sr, hop_length=hop, x_axis="time", y_axis=scale, ax=axs[1], cmap="magma", vmin=-80,
                             x_coords=np.linspace(t0, t1, D.shape[1]))
    axs[1].set_ylim(fmin, fmax)
    k = np.ceil(t0 / beat)
    while k * beat < t1:
        axs[0].axvline(k * beat, color="cyan", lw=0.5)
        k += 1
    axs[0].set_title(f"{name}  ({t0:.1f}-{t1:.1f}s, cyan = beat grid @ {bpm} BPM)")
    plt.tight_layout(); plt.savefig(f"{out}/zoom_{name}.png", dpi=100); plt.close()

zoom("intro_0-4s", 0, 4, fmin=80, fmax=8000)
zoom("drums_enter_25-30s", 25, 30)
zoom("drop_36-41s", 36, 41)
zoom("drop_lowend_38-40s", 38.0, 40.0, fmin=20, fmax=600, scale="linear", nfft=8192, hop=64)
zoom("breakdown_14-20s", 14, 20)
zoom("end_47-51.5s", 47, 51.5)
