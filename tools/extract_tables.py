#!/usr/bin/env python3
"""One-time extraction of the ISO 11172-3 Huffman code tables into tools/data/huffman.json.

The code tables are facts of the standard. They are recovered here from the lookup structures of
minimp3 (CC0, https://github.com/lieff/minimp3), by walking its multi-level tables and listing
every (codeword, x, y) leaf. Every table is then checked: complete prefix code (Kraft sum = 1)
and the expected number of leaves.

usage: python3 tools/extract_tables.py path/to/minimp3.h
"""
import json, re, sys, os
from fractions import Fraction

src = open(sys.argv[1]).read()


def arr(name, typ):
    i = src.index(f'static const {typ} {name}[')
    i = src.index('{', i) + 1
    j = src.index('};', i)
    return [int(x) for x in re.findall(r'-?\d+', src[i:j])]


tabs = arr('tabs', 'int16_t')
tabindex = arr('tabindex', 'int16_t')
tab32 = arr('tab32', 'uint8_t')
tab33 = arr('tab33', 'uint8_t')
linbits = arr('g_linbits', 'uint8_t')


def walk(base):
    """Walk one big-values table of minimp3: first level 5 bits, pointers (leaf < 0) to sub-levels."""
    codes = {}

    def rec(off, w, prefix, plen):
        for idx in range(1 << w):
            e = tabs[base + off + idx]
            if e >= 0:
                n = e >> 8                       # bits of this level that belong to the code
                code = (prefix << n) | (idx >> (w - n))
                L = plen + n
                x, y = e & 15, (e >> 4) & 15
                key = (code, L)
                if key in codes:
                    assert codes[key] == (x, y)
                else:
                    codes[key] = (x, y)
            else:
                nw = e & 7
                noff = -(e >> 3)
                rec(noff, nw, (prefix << w) | idx, plen + w)
    rec(0, 5, 0, 0)
    # remove entries that are prefixes artefacts: keep only codes not prefix-extended by others
    return [(c, L, x, y) for (c, L), (x, y) in sorted(codes.items(), key=lambda t: (t[0][1], t[0][0]))]


def count1(tab):
    codes = {}
    for v in range(64):                          # every 6-bit pattern
        leaf = tab[v >> 2]
        if not (leaf & 8):
            leaf = tab[(leaf >> 3) + ((v & 3) >> (2 - (leaf & 3)))]
        L = leaf & 7
        code = v >> (6 - L)
        vals = [(leaf >> (7 - s)) & 1 for s in range(4)]
        key = (code, L)
        if key in codes:
            assert codes[key] == vals
        codes[key] = vals
    return [(c, L, *vals) for (c, L), vals in sorted(codes.items(), key=lambda t: (t[0][1], t[0][0]))]


out = {'big': {}, 'count1': {}, 'linbits': linbits}
expect = {1: 4, 2: 9, 3: 9, 5: 16, 6: 16, 7: 36, 8: 36, 9: 36, 10: 64, 11: 64, 12: 64, 13: 256, 15: 256, 16: 256, 24: 256}
for t in sorted(expect):
    codes = walk(tabindex[t])
    kraft = sum(Fraction(1, 1 << L) for _, L, _, _ in codes)
    vals = {(x, y) for _, _, x, y in codes}
    assert kraft == 1, (t, kraft)
    assert len(codes) == expect[t] == len(vals), (t, len(codes))
    out['big'][t] = [[c, L, x, y] for c, L, x, y in codes]
    print(f'table {t:2d}: {len(codes):3d} codes, max length {max(L for _, L, _, _ in codes)}')
for name, tab in (('A', tab32), ('B', tab33)):
    codes = count1(tab)
    kraft = sum(Fraction(1, 1 << c[1]) for c in codes)
    assert kraft == 1 and len(codes) == 16, (name, kraft, len(codes))
    out['count1'][name] = [list(c) for c in codes]
    print(f'count1 {name}: 16 codes, max length {max(c[1] for c in codes)}')
os.makedirs(os.path.join(os.path.dirname(__file__), 'data'), exist_ok=True)
json.dump(out, open(os.path.join(os.path.dirname(__file__), 'data', 'huffman.json'), 'w'))
print('written tools/data/huffman.json')
