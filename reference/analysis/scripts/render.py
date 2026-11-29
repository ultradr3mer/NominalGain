import sys, numpy as np, pretty_midi, soundfile as sf, scipy.signal as ss
O=sys.argv[1]; sr=44100
def synth(path, wave, gain):
    pm=pretty_midi.PrettyMIDI(path)
    return pm.synthesize(fs=sr, wave=wave)*gain
saw=lambda x: ss.sawtooth(x)
lead=synth(f"{O}/lead_melody_mono.mid", saw, 0.25)
bass=synth(f"{O}/bass_line_mono.mid", lambda x: ss.square(x), 0.2)
for name,a in (("lead_melody_preview",lead),("bass_line_preview",bass)):
    sf.write(f"{O}/{name}.wav", a/np.max(np.abs(a))*0.8, sr)
n=max(len(lead),len(bass)); mix=np.zeros(n); mix[:len(lead)]+=lead; mix[:len(bass)]+=bass
sf.write(f"{O}/melody_plus_bass_preview.wav", mix/np.max(np.abs(mix))*0.8, sr)
