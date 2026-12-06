#!/usr/bin/env python3
"""Compares the PCM captured from the SoC's I2S output with the native decoder's WAV of the same
file: finds the alignment from the first audible sample, skips the volume ramp, and requires
bit-exact samples. Usage: cmp_play.py captured.wav reference.wav"""
import sys, wave
import numpy as np
def rd(f):
    w = wave.open(f)
    return np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').reshape(-1, 2).astype(int)
a, b = rd(sys.argv[1]), rd(sys.argv[2])
sa = np.nonzero(np.abs(a).sum(1))[0][0] + 1100   # AUD ramps the gain up over the first 1024 samples
w = a[sa:sa + 4096]
best = min(range(max(0, sa - 3000), sa + 3000), key=lambda o: np.abs(b[o:o + len(w)] - w).sum() if o + len(w) <= len(b) else 1e18)
n = min(len(a) - sa, len(b) - best)
d = a[sa:sa + n] - b[best:best + n]
print(f'offset {best - sa} frames')
bad = np.count_nonzero(np.abs(d).sum(1))
print(f'{n} frames compared after the ramp, {bad} different, max |diff| {np.abs(d).max() if n > 0 else 0}')
sys.exit(1 if bad or n <= 0 else 0)
