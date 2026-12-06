#!/usr/bin/env python3
"""Generates every constant table of the L3D decoder from tools/data/*:

  rtl/l3d/huff_rom.hex     Huffman tree ROM (16-bit entries)        + rtl/l3d/huff_roots.vh
  rtl/l3d/pow43_rom.hex    |is|^(4/3) for 0..1023, {E[4:0], M[16:0]} (22 bits)
  rtl/l3d/coef_rom.hex     SYN coefficient ROM, 2048 x 18 bit (layout in COEF_* below)
  rtl/l3d/l3d_consts.vh    small constants (2^(m/12), sqrt(1/2), alias cs/ca, ROM offsets)
  tools/model/l3tables.h   the same tables for the C model and the native decoder

Number formats follow the design document: cos and alias coefficients s0.17 (clamped to
+-131071), windows, D and 2^(m/12) s1.16. Rounding is to nearest, ties away from zero.
"""
import json, math, os
from fractions import Fraction
from decimal import Decimal, getcontext

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'tools', 'data')
RTL = os.path.join(ROOT, 'rtl', 'l3d')
MODEL = os.path.join(ROOT, 'tools', 'model')
getcontext().prec = 60


def rnd(x):
    return int(math.floor(x + 0.5)) if x >= 0 else -int(math.floor(-x + 0.5))


def s17(x):
    return max(-131071, min(131071, rnd(x * 131072)))


def s16(x):
    v = rnd(x * 65536)
    assert -131072 <= v <= 131071
    return v


# ------------------------------------------------------------------ Huffman ROM
huff = json.load(open(os.path.join(DATA, 'huffman.json')))
LINBITS = huff['linbits']


def build_tree(codes):
    """codes: list of (code, length, payload8). Returns (nodes, root) where nodes is a list of
    arrays of entries; entries are ('leaf', n, payload) or ('node', child_index)."""
    nodes = []

    def make(sub, depth):
        # sub: list of (code, length, payload) with depth bits already consumed
        maxrem = max(L - depth for c, L, p in sub)
        w = min(4, maxrem)
        me = len(nodes)
        nodes.append(None)
        ent = [None] * (1 << w)
        for idx in range(1 << w):
            # codes whose next bits (up to w) match idx
            leafs = []
            longer = []
            for c, L, p in sub:
                rem = L - depth
                bits = (c >> max(0, rem - w)) & ((1 << min(rem, w)) - 1) if rem > 0 else 0
                if rem <= w:
                    if (idx >> (w - rem)) == bits:
                        leafs.append((c, L, p))
                else:
                    if idx == ((c >> (rem - w)) & ((1 << w) - 1)):
                        longer.append((c, L, p))
            if leafs:
                assert len(leafs) == 1 and not longer
                c, L, p = leafs[0]
                ent[idx] = ('leaf', L - depth, p)
            else:
                assert longer, 'incomplete code'
                ent[idx] = ('node', make(longer, depth + w))
        nodes[me] = (w, ent)
        return me
    root = make(codes, 0)
    return nodes, root


rom = []
roots = {}                     # table id -> (addr, w)
tables = {}
for t, codes in huff['big'].items():
    tables[int(t)] = [(c, L, (x << 4) | y) for c, L, x, y in codes]
tables[32] = [(c, L, (v << 3) | (w << 2) | (x << 1) | y) for c, L, v, w, x, y in huff['count1']['A']]
tables[33] = [(c, L, (v << 3) | (w << 2) | (x << 1) | y) for c, L, v, w, x, y in huff['count1']['B']]
for t in sorted(tables):
    nodes, root = build_tree(tables[t])
    base = {}
    for i, (w, ent) in enumerate(nodes):
        base[i] = len(rom)
        rom.extend([None] * (1 << w))
    for i, (w, ent) in enumerate(nodes):
        for idx, e in enumerate(ent):
            if e[0] == 'leaf':
                assert 1 <= e[1] <= 4
                rom[base[i] + idx] = 0x8000 | (e[1] << 12) | e[2]
            else:
                cw = nodes[e[1]][0]
                rom[base[i] + idx] = ((cw - 1) << 13) | base[e[1]]
    roots[t] = (base[root], nodes[root][0])
assert len(rom) <= 8192
# tables sharing trees: 16..23 -> 16, 24..31 -> 24
ROOTS = []
for t in range(34):
    src = 16 if 16 <= t <= 23 else (24 if 24 <= t <= 31 else t)
    if src in roots:
        a, w = roots[src]
        ROOTS.append((1, a, w))
    else:
        ROOTS.append((0, 0, 1))          # table 0 (all zero), 4, 14 (invalid)
print(f'Huffman ROM: {len(rom)} entries of 16 bits ({len(rom) * 16 / 18432:.2f} BSRAM of 18 Kbit)')

# ------------------------------------------------------------------ pow 4/3
POW43 = []
for i in range(1024):
    if i == 0:
        POW43.append((0, 0))
        continue
    c = round(i ** (1 / 3))
    if c ** 3 == i:
        v = Decimal(c ** 4)
    else:
        v = Decimal(i) ** (Decimal(4) / Decimal(3))
    E = int(math.floor(math.log2(float(v))))
    while Decimal(2) ** E > v:
        E -= 1
    while Decimal(2) ** (E + 1) <= v:
        E += 1
    M = int((v * Decimal(2) ** (16 - E)).to_integral_value(rounding='ROUND_HALF_UP'))
    if M == 1 << 17:
        M, E = 1 << 16, E + 1
    assert (1 << 16) <= M < (1 << 17) and 0 <= E < 32
    POW43.append((M, E))

# ------------------------------------------------------------------ constants
F12 = [rnd(2 ** (b / 12) * 65536) for b in range(12)]
SQRTH = s17(math.sqrt(0.5))
ALIAS_C = [-0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037]
ALIAS_CS = [s17(1 / math.sqrt(1 + c * c)) for c in ALIAS_C]
ALIAS_CA = [s17(c / math.sqrt(1 + c * c)) for c in ALIAS_C]

# ------------------------------------------------------------------ SYN coefficient ROM
U36 = list(range(0, 9)) + list(range(18, 27))           # distinct outputs of the 36-point IMDCT
U12 = [0, 1, 2, 6, 7, 8]                                 # distinct outputs of the 12-point IMDCT
IM36 = [[s17(math.cos(math.pi / 72 * (2 * i + 19) * (2 * k + 1))) for k in range(18)] for i in U36]
IM12 = [[s17(math.cos(math.pi / 24 * (2 * i + 7) * (2 * k + 1))) for k in range(6)] for i in U12]


def win(bt):
    w = []
    for i in range(36):
        if bt == 0:
            v = math.sin(math.pi / 36 * (i + 0.5))
        elif bt == 1:
            v = math.sin(math.pi / 36 * (i + 0.5)) if i < 18 else (1.0 if i < 24 else (math.sin(math.pi / 12 * (i - 18 + 0.5)) if i < 30 else 0.0))
        else:  # 3
            v = 0.0 if i < 6 else (math.sin(math.pi / 12 * (i - 6 + 0.5)) if i < 12 else (1.0 if i < 18 else math.sin(math.pi / 36 * (i + 0.5))))
        w.append(s16(v))
    return w


WIN = {0: win(0), 1: win(1), 3: win(3)}
WINS = [s16(math.sin(math.pi / 12 * (i + 0.5))) for i in range(12)]
COS128 = [s17(math.cos(math.pi * j / 64)) for j in range(128)]
D = [int(l) for l in open(os.path.join(DATA, 'synth_window.txt'))]
assert len(D) == 512

COEF = []
OFF = {}


def put(name, vals):
    OFF[name] = len(COEF)
    COEF.extend(vals)


put('IM36', [c for row in IM36 for c in row])          # 18 x 18
put('IM12', [c for row in IM12 for c in row])          # 6 x 6
put('WIN0', WIN[0])
put('WIN1', WIN[1])
put('WIN3', WIN[3])
put('WINS', WINS)
put('COS128', COS128)
put('D', D)
assert len(COEF) <= 2048
COEF += [0] * (2048 - len(COEF))
print(f'coefficient ROM: {OFF["D"] + 512} words used of 2048')

# ------------------------------------------------------------------ write RTL files
os.makedirs(RTL, exist_ok=True)
with open(os.path.join(RTL, 'huff_rom.hex'), 'w') as f:
    for v in rom + [0] * (4096 - len(rom)):
        f.write(f'{v:04x}\n')
with open(os.path.join(RTL, 'pow43_rom.hex'), 'w') as f:
    for M, E in POW43:
        f.write(f'{(E << 17) | M:06x}\n')
with open(os.path.join(RTL, 'coef_rom.hex'), 'w') as f:
    for v in COEF:
        f.write(f'{v & 0x3ffff:05x}\n')
with open(os.path.join(RTL, 'huff_roots.vh'), 'w') as f:
    f.write('// generated by tools/gen_tables.py: {valid, root address[12:0], root width-1[1:0]} per table\n')
    f.write('function [15:0] huff_root;\n  input [5:0] t;\n  begin\n    case (t)\n')
    for t, (ok, a, w) in enumerate(ROOTS):
        f.write(f"      6'd{t}: huff_root = {{1'b{ok}, 13'd{a}, 2'd{w - 1}}};\n")
    f.write("      default: huff_root = 16'd0;\n    endcase\n  end\nendfunction\n")
    f.write('function [3:0] huff_linbits;\n  input [4:0] t;\n  begin\n    case (t)\n')
    for t in range(32):
        f.write(f"      5'd{t}: huff_linbits = 4'd{LINBITS[t]};\n")
    f.write("      default: huff_linbits = 4'd0;\n    endcase\n  end\nendfunction\n")
with open(os.path.join(RTL, 'l3d_consts.vh'), 'w') as f:
    f.write('// generated by tools/gen_tables.py\n')
    f.write('function [17:0] f12;\n  input [3:0] b;\n  begin\n    case (b)\n')
    for b, v in enumerate(F12):
        f.write(f"      4'd{b}: f12 = 18'd{v};\n")
    f.write("      default: f12 = 18'd0;\n    endcase\n  end\nendfunction\n")
    for nm, arr in (('alias_cs', ALIAS_CS), ('alias_ca', ALIAS_CA)):
        f.write(f'function signed [17:0] {nm};\n  input [2:0] i;\n  begin\n    case (i)\n')
        for i, v in enumerate(arr):
            f.write(f"      3'd{i}: {nm} = {'-' if v < 0 else ''}18'sd{abs(v)};\n")
        f.write("    endcase\n  end\nendfunction\n")
    f.write(f'localparam signed [17:0] SQRTH = 18\'sd{SQRTH};\n')
    for k, v in OFF.items():
        f.write(f'localparam [10:0] OFF_{k} = 11\'d{v};\n')

# ------------------------------------------------------------------ C header
os.makedirs(MODEL, exist_ok=True)


def carr(typ, name, vals, per=16):
    s = f'static const {typ} {name}[{len(vals)}] = {{\n'
    for i in range(0, len(vals), per):
        s += '    ' + ', '.join(str(v) for v in vals[i:i + per]) + ',\n'
    return s + '};\n'


with open(os.path.join(MODEL, 'l3tables.h'), 'w') as f:
    f.write('/* generated by tools/gen_tables.py: constant tables of the L3D decoder */\n#pragma once\n#include <stdint.h>\n')
    f.write(carr('uint16_t', 'HUFF_ROM', rom))
    f.write(carr('uint16_t', 'HUFF_ROOT', [(ok << 15) | (a << 2) | (w - 1) for ok, a, w in ROOTS]))
    f.write(carr('uint8_t', 'HUFF_LINBITS', LINBITS))
    f.write(carr('uint32_t', 'POW43_M', [m for m, e in POW43]))
    f.write(carr('uint8_t', 'POW43_E', [e for m, e in POW43]))
    f.write(carr('int32_t', 'F12', F12))
    f.write(f'#define SQRTH {SQRTH}\n')
    f.write(carr('int32_t', 'ALIAS_CS', ALIAS_CS))
    f.write(carr('int32_t', 'ALIAS_CA', ALIAS_CA))
    f.write(carr('int32_t', 'COEF', COEF[:OFF['D'] + 512]))
    for k, v in OFF.items():
        f.write(f'#define OFF_{k} {v}\n')
print('written', RTL, MODEL)
