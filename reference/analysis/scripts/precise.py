import sys, numpy as np, librosa, scipy.signal as ss
y, sr = librosa.load(sys.argv[1], sr=None)
# kick onsets via low band envelope 26.3-48.3s
sos=ss.butter(4,[150,400],"bandpass",fs=sr,output="sos")
seg=y[int(26.2*sr):int(48.3*sr)]
env=np.abs(ss.hilbert(ss.sosfiltfilt(sos,seg)))
env=ss.sosfiltfilt(ss.butter(2,40,fs=sr,output="sos"),env)
pk,_=ss.find_peaks(env,distance=int(0.3*sr),height=env.max()*0.3)
t=pk/sr+26.2; d=np.diff(t)
d=d[(d>0.3)&(d<0.42)]
print("kicks",len(t),"median interval",np.median(d),"BPM",60/np.median(d),"fit BPM",60/np.polyfit(np.arange(len(t)),t,1)[0])
print("first kicks",np.round(t[:6],3))
# low tail pitch, 38.6-48.2, long FFT
s2=y[int(38.6*sr):int(48.2*sr)]
F=np.abs(np.fft.rfft(s2*np.hanning(len(s2)))); f=np.fft.rfftfreq(len(s2),1/sr)
m=(f>40)&(f<80); p=f[m][np.argmax(F[m])]; print("tail fundamental %.2f Hz"%p, librosa.hz_to_note(p, cents=True))
for h in (2,3,4,5):
    mm=(f>p*h-4)&(f<p*h+4); print(" harmonic",h, "%.1f dB"%(20*np.log10(F[mm].max()/F[m].max())))
print("tuning offset (lead, 0-14s, fraction of semitone):", librosa.estimate_tuning(y=y[:14*sr], sr=sr))
