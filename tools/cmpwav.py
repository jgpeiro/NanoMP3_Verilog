#!/usr/bin/env python3
"""Compare a decoded 16-bit WAV with a float reference (raw f32le stereo, as written by
test/make_corpus.sh) using the ISO 11172-4 accuracy criteria.
usage: cmpwav.py out.wav ref.f32 [--quiet]  (exit 1 if 'limited accuracy' fails)"""
import sys, numpy as np

def readwav(p):
    d = open(p, 'rb').read()
    i = d.index(b'data')
    return np.frombuffer(d[i + 8:], dtype='<i2').astype(np.float64).reshape(-1, 2) / 32768.0

a = readwav(sys.argv[1])
r = np.fromfile(sys.argv[2], dtype='<f4').astype(np.float64).reshape(-1, 2)
r = np.clip(r, -1.0, 32767 / 32768)
best = None
for lag in range(-1152, 1153, 1):
    if lag >= 0: x, y = a[lag:], r
    else: x, y = a, r[-lag:]
    n = min(len(x), len(y)) - 2304
    if n < 1000: continue
    e = x[1152:n] - y[1152:n]
    rms = np.sqrt(np.mean(e * e))
    if best is None or rms < best[1]:
        best = (lag, rms, np.max(np.abs(e)), n)
    if lag == 0 and rms < 1e-3: break
lag, rms, mx, n = best
full = 2 ** -15 / np.sqrt(12)
lim = 2 ** -11 / np.sqrt(12)
verdict = 'FULL' if (rms < full and mx <= 2 ** -14) else ('LIMITED' if rms < lim else 'FAIL')
print(f'{sys.argv[1]}: lag {lag}, rms {rms * 32768:.3f} LSB ({20*np.log10(rms+1e-20):.1f} dBFS), max {mx * 32768:.1f} LSB -> {verdict}')
sys.exit(1 if verdict == 'FAIL' else 0)
