#!/usr/bin/env python3
"""Recover the ISO 11172-3 synthesis window D[i] (as integers in units of 2^-16, which is exact)
from impulse responses of a float synthesis filterbank (tools/extract_window.c built against
minimp3.h, output on stdin). pcm_t[j] = D[32t + j] * N[j + 32 (t mod 2)][k] for a single impulse
in subband k at slot 0; minimp3's output is scaled by 2. The entries with j = 16, t even multiply
V[16] = 0 and cannot be observed; they follow from the antisymmetry D[512 - i] = -D[i]."""
import math, sys, os
rows = [list(map(float, l.split())) for l in sys.stdin]
D = [None] * 512
for t in range(16):
    for j in range(32):
        i = j + 32 * (t % 2)
        k = max(range(32), key=lambda k: abs(math.cos((16 + i) * (2 * k + 1) * math.pi / 64)))
        n = math.cos((16 + i) * (2 * k + 1) * math.pi / 64)
        if abs(n) < 1e-6:
            continue
        v = rows[k][32 * t + j] / n / 2 * 65536
        assert abs(v - round(v)) < 0.1
        D[32 * t + j] = round(v)
for i in range(512):
    if D[i] is None:
        D[i] = -D[512 - i]
assert D[1] == -1 and D[256] == 75038 and D[255] == -74992 and D[16] == -5
out = os.path.join(os.path.dirname(__file__), 'data', 'synth_window.txt')
open(out, 'w').write('\n'.join(map(str, D)) + '\n')
print('written', out)
