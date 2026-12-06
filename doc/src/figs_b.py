"""Layer III figures: frame, decoding chain, costs, L3D internals, SYN internals."""
import math
from figlib import *

FIG = 'fig/'


# ---------------------------------------------------------------- frame layout + reservoir
def frame():
    s = SVG(760, 250)
    s.text(10, 16, 'one MPEG-1 Layer III frame, stereo, 128 kbit/s at 44.1 kHz: 417 or 418 bytes, 1 152 samples per channel, 26.1 ms', size=7.5, color='#555', italic=True)
    x = 10
    parts = [('header', 32, 'gray', '32 bits'), ('CRC', 16, 'white', '16 (opt.)'), ('side info', 256, 'yellow', '32 B (17 B mono)'),
             ('main data', 2600, 'blue', 'scalefactors + Huffman codes'), ('ancillary', 260, 'white', 'ID, LAME tag…')]
    tot = sum(p[1] for p in parts)
    W = 740
    for n, b, k, sub in parts:
        w = {'header': 60, 'CRC': 52, 'side info': 96, 'main data': 452, 'ancillary': 80}[n]
        f, st, ink = PAL[k]
        s.rect(x, 26, w, 34, f, st, sw=1, rx=2)
        s.text(x + w / 2, 41, n, size=8, weight=700, anchor='middle', color=ink)
        s.text(x + w / 2, 53, sub, size=6.5, anchor='middle', color='#555')
        if n == 'main data':
            mx, mw = x, w
        x += w
    # header fields
    hdr = [('sync', 11), ('ID', 2), ('layer', 2), ('P', 1), ('bitrate', 4), ('fs', 2), ('pad', 1), ('priv', 1), ('mode', 2), ('ext', 2), ('C', 1), ('O', 1), ('emph', 2)]
    x = 10
    for n, b in hdr:
        w = b * 13.5
        s.rect(x, 86, w, 26, '#eeeeee', '#9a9a9a', sw=0.8, rx=0)
        s.text(x + w / 2, 97, n, size=6.8, anchor='middle', color='#333')
        s.text(x + w / 2, 107, str(b), size=6, anchor='middle', color='#777')
        x += w
    s.line(10, 60, 10, 86, '#999', 0.6, dash='2 2')
    s.line(48, 60, x, 86, '#999', 0.6, dash='2 2')
    s.text(x + 10, 97, '0xFFFB 9064: MPEG-1, Layer III, no CRC, 128 kbit/s, 44.1 kHz,', size=7, color='#555', family=MONO)
    s.text(x + 10, 108, 'no padding, joint stereo with M/S', size=7, color='#555', family=MONO)
    # main data split
    sub = [('gr0 ch0', 'pink'), ('gr0 ch1', 'lav'), ('gr1 ch0', 'pink'), ('gr1 ch1', 'lav')]
    y = 140
    s.text(10, y - 6, 'main data of one frame (part2 = scalefactors, part3 = Huffman codes; sizes from part2_3_length)', size=7, color='#555', italic=True)
    x = 10
    ws = [170, 150, 190, 140]
    for (n, k), w in zip(sub, ws):
        f, st, ink = PAL[k]
        s.rect(x, y, w * 0.22, 30, '#fff7e6', '#e39b4f', sw=0.8, rx=0)
        s.text(x + w * 0.11, y + 19, 'sf', size=6.8, anchor='middle', color='#7d420c')
        s.rect(x + w * 0.22, y, w * 0.78, 30, f, st, sw=0.8, rx=0)
        s.text(x + w * 0.22 + w * 0.39, y + 13, n, size=7.5, weight=700, anchor='middle', color=ink)
        s.text(x + w * 0.22 + w * 0.39, y + 24, 'big values · count1', size=6.3, anchor='middle', color='#555')
        x += w
    s.rect(x, y, 70, 30, '#ffffff', '#9a9a9a', sw=0.8, rx=0, dash='3 2')
    s.text(x + 35, y + 19, 'stuffing', size=6.8, anchor='middle', color='#777')
    # reservoir illustration
    y2 = 196
    s.text(10, y2 - 4, 'bit reservoir: main_data_begin points back into the main data of earlier frames', size=7, color='#555', italic=True)
    fx = [10, 250, 490]
    for i, x0 in enumerate(fx):
        s.rect(x0, y2 + 4, 22, 26, '#eeeeee', '#9a9a9a', sw=0.8, rx=0)
        s.text(x0 + 11, y2 + 21, 'H+S', size=6, anchor='middle')
        s.rect(x0 + 22, y2 + 4, 212, 26, '#ffffff', '#9a9a9a', sw=0.8, rx=0)
        s.text(x0 + 30, y2 + 40, f'frame n{"-1" if i == 0 else ("" if i == 1 else "+1")}', size=6.5, color='#777')
    s.rect(152, y2 + 4, 92, 26, '#dbe8f6', '#6c9bd2', sw=0.8, rx=0)
    s.rect(272, y2 + 4, 150, 26, '#dbe8f6', '#6c9bd2', sw=0.8, rx=0)
    s.text(347, y2 + 21, 'main data of frame n', size=7, anchor='middle', color='#1d4a80', weight=700)
    s.text(198, y2 + 21, '(part 1)', size=6.5, anchor='middle', color='#1d4a80')
    s.rect(422, y2 + 4, 62, 26, '#f7dbe2', '#c84063', sw=0.8, rx=0)
    s.rect(512, y2 + 4, 40, 26, '#f7dbe2', '#c84063', sw=0.8, rx=0)
    s.text(453, y2 + 21, 'n+1', size=7, anchor='middle', color='#7a1c38', weight=700)
    s.arrow([(272, y2 + 46), (152, y2 + 46)], color=C_RED)
    s.text(212, y2 + 44, 'main_data_begin (bytes)', size=6.5, anchor='middle', color=C_RED)
    s.save(FIG + 'frame.svg')


# ---------------------------------------------------------------- decoding chain with HW/SW split
def chain():
    s = SVG(760, 230)
    st = [('sync, header', 'white', 'FW'), ('side info', 'white', 'FW'), ('bit reservoir', 'yellow', 'FW→L3D'),
          ('scale-factors', 'white', 'FW'), ('Huffman', 'pink', 'SPE'), ('requantize', 'pink', 'SPE'),
          ('reorder', 'pink', 'SPE/SYN'), ('stereo', 'pink', 'SPE'), ('alias', 'pink', 'SPE'),
          ('IMDCT + window', 'lav', 'SYN'), ('overlap, inversion', 'lav', 'SYN'), ('polyphase synthesis', 'lav', 'SYN'),
          ('PCM out', 'orange', 'AUD')]
    # two rows
    w, h = 100, 46
    pos = []
    for i in range(7):
        pos.append((10 + i * 106, 40))
    for i in range(6):
        pos.append((10 + (6 - i) * 106, 140))
    for i, ((n, k, who), (x, y)) in enumerate(zip(st, pos)):
        s.box(x, y, w, h, k, n, [who], tsize=8, lsize=6.8)
    for i in range(6):
        s.arrow([(pos[i][0] + w, 63), (pos[i + 1][0], 63)], color=C_DATA)
    s.arrow([(pos[6][0] + w / 2, 86), (pos[6][0] + w / 2, 104), (pos[7][0] + w / 2, 104), (pos[7][0] + w / 2, 140)], color=C_DATA)
    for i in range(7, 12):
        s.arrow([(pos[i][0], 163), (pos[i + 1][0] + w, 163)], color=C_DATA)
    s.text(10, 18, 'Layer III decoding chain and where each step runs. FW: PicoRV32 firmware; SPE, SYN: L3D engines; AUD: audio block.', size=7.5, color='#555', italic=True)
    s.text(10, 30, 'per granule (576 lines) and channel', size=7, color='#999', italic=True)
    s.text(10 + 3 * 106 + 50, 210, 'reorder: short-block lines stay in sfb/window order in the spectral RAM; SYN reads them through a 192-entry map', size=6.8, anchor='middle', color='#555')
    s.text(10 + 3 * 106 + 50, 222, 'white: firmware on the PicoRV32 · yellow: shared buffer · pink: SPE · lavender: SYN · orange: audio block', size=6.8, anchor='middle', color='#555')
    s.line(10, 120, 750, 120, '#ddd', 0.6, dash='2 3')
    s.save(FIG + 'chain.svg')


# ---------------------------------------------------------------- cost chart
def cost():
    rows = [('Huffman decode', 2.5, 'pink', '≈ 1.5 clocks per codeword + zero fill (software: ≈ 40)'),
            ('requantize', 0.58, 'pink', 'pow 4/3 + 2^(q/4): table + 1 multiply'),
            ('stereo (M/S)', 0.58, 'pink', '2 multiplies per line pair'),
            ('alias reduction', 1.0, 'pink', '31 × 8 butterflies, 4 multiplies'),
            ('IMDCT + window', 11.8, 'lav', '32 × (324 + 36) MAC'),
            ('polyphase synthesis', 27.6, 'lav', '18 × (1 024 + 512) MAC'),
            ('scalefactors + gains', 0.6, 'white', 'PicoRV32 cycles, through BS_GET (not L3D)'),
            ('headers, side info, copy', 0.9, 'white', 'PicoRV32 cycles, share per granule and channel')]
    s = SVG(740, 250)
    x0, sc = 150, 15.5
    s.text(10, 14, 'thousands of clock cycles per granule and channel in L3D (1 MAC per clock), next to what the step does', size=7.5, color='#555', italic=True)
    y = 26
    for n, v, k, note in rows:
        f, stc, ink = PAL[k]
        s.text(x0 - 8, y + 13, n, size=7.8, anchor='end', color='#333')
        s.rect(x0, y, v * sc, 18, f, stc, sw=0.9, rx=1)
        s.text(x0 + v * sc + 5, y + 13, f'{v:g} k', size=7.5, weight=700, color=ink)
        s.text(x0 + v * sc + 40, y + 13, note, size=6.8, color='#666')
        y += 24
    tot = sum(r[1] for r in rows[:6])
    s.text(x0, y + 14, f'L3D total ≈ {tot:.0f} k cycles per granule and channel → 153 granule-channels/s at 44.1 kHz stereo → {tot*153/1000:.1f} M cycles/s = {tot*153/540:.1f} % of 54 MHz', size=7.5, color=C_RED, weight=500)
    s.save(FIG + 'cost.svg')


# ---------------------------------------------------------------- L3D block diagram
def l3d():
    s = SVG(760, 420)
    s.region(8, 8, 744, 404, 'pink', 'L3D · clk_sys 54 MHz · 0x3000_0000')
    s.box(20, 40, 110, 70, 'green', 'bus slave', ['registers 0x000', 'RES window 0x1000', 'DESC 0x2000', 'BINMAP 0x3000'], lsize=6.5)
    s.box(20, 130, 110, 64, 'gray', 'command FIFO', ['16 × {op, slot}', 'HUFF, STEREO', 'ALIAS, COMMIT'], lsize=6.5)
    s.box(20, 214, 110, 80, 'gray', 'descriptor RAM', ['4 slots × 64 words', 'side info per gr/ch', 'region bounds', 'gain table (≤ 40)'], lsize=6.5)
    s.box(160, 40, 120, 70, 'yellow', 'reservoir RAM', ['4 KB ring, 32-bit', 'port A: CPU write/read', 'port B: bit readers'], lsize=6.5)
    s.box(160, 130, 120, 44, 'orange', 'bit reader A', ['BS_POS, BS_GET[n] (CPU)'], lsize=6.5)
    s.box(160, 184, 120, 44, 'orange', 'bit reader B', ['64-bit window (Huffman)'], lsize=6.5)
    s.arrow([(130, 75), (160, 75)], color=C_DATA, both=True)
    s.arrow([(220, 110), (220, 130)], color=C_DATA)
    s.arrow([(250, 110), (250, 184)], color=C_DATA)
    s.arrow([(130, 152), (160, 152)], color=C_DATA, both=True)
    s.box(310, 40, 130, 88, 'pink', 'Huffman decoder', ['table walker, 4-bit steps', 'region / table select', 'linbits, signs', 'count1 quads, part3 end', '≈ 1.5 clocks / codeword'], lsize=6.5)
    s.box(310, 146, 130, 40, 'pink', 'Huffman ROM', ['≈ 3 K × 16 bit'], lsize=6.5)
    s.arrow([(375, 128), (375, 146)], color=C_DATA, both=True)
    s.arrow([(280, 206), (296, 206), (296, 84), (310, 84)], color=C_DATA)
    s.box(470, 40, 130, 88, 'pink', 'requantizer', ['band counter + q table', '|is|^4/3: ROM + interp.', '× 2^(m/12), shift', 'xr in s3.20', '1 line per clock'], lsize=6.5)
    s.box(470, 146, 130, 40, 'pink', 'pow⁴ᐟ³ ROM', ['1 024 × 22 bit (mant, exp)'], lsize=6.5)
    s.arrow([(535, 128), (535, 146)], color=C_DATA, both=True)
    s.arrow([(440, 84), (470, 84)], color=C_DATA)
    s.label(455, 79, '(x, y)', size=6)
    s.box(630, 40, 110, 88, 'yellow', 'spectral RAM', ['2 granules ×', '2 channels × 576', '24 bit, dual port', 'buffer A / B'], lsize=6.5)
    s.arrow([(600, 84), (630, 84)], color=C_DATA)
    s.box(470, 214, 130, 80, 'pink', 'stereo / alias unit', ['M/S: (M±S)·√½', 'intensity: kL, kR per band', 'alias: cs/ca butterflies', 'read-modify-write, 1 MAC'], lsize=6.5)
    s.arrow([(705, 128), (705, 254), (600, 254)], color=C_DATA, both=True)
    s.box(310, 214, 130, 80, 'cyan', 'spectrum tap', ['|xr| → 32 bins', 'BINMAP_L / BINMAP_S', 'sum per granule', '→ DISP.VIS_IN'], lsize=6.5)
    s.arrow([(470, 118), (455, 118), (455, 200), (380, 200), (380, 214)], color=C_GREEN, dash='3 2')
    s.box(20, 316, 110, 80, 'gray', 'sequencer', ['pops commands', 'owns buffer flags', 'raises IRQ, STATUS', 'error / overrun'], lsize=6.5)
    s.box(160, 316, 440, 80, 'lav', 'SYN · synthesis engine', ['IMDCT 36 / 3 × 12 (18 unique outputs × 18 MAC), windows 0–3, overlap RAM 2 × 576', 'frequency inversion, polyphase matrixing (32 × 32 MAC) into U RAM, window D[512] (16 MAC / sample)', 'one 24 × 18 MAC, 48-bit accumulator · output 16-bit PCM with rounding and saturation', 'starts when a spectral buffer is FULL and the PCM FIFO has 32 free entries'], lsize=6.6, tsize=8.5)
    s.arrow([(650, 128), (650, 140), (615, 140), (615, 340), (600, 340)], color=C_DATA)
    s.box(630, 316, 110, 80, 'orange', 'PCM out', ['32 stereo pairs', 'per slot', '→ AUD PCM FIFO', '(1K × 32, async)'], lsize=6.5)
    s.arrow([(600, 380), (630, 380)], color=C_DATA)
    s.arrow([(75, 194), (75, 214)], color=C_GRAY)
    s.arrow([(75, 294), (75, 316)], color=C_GRAY)
    s.arrow([(130, 356), (160, 356)], color=C_GRAY)
    s.save(FIG + 'l3d.svg')


# ---------------------------------------------------------------- reservoir ring
def reservoir():
    s = SVG(720, 210)
    cx, cy, r1, r2 = 120, 105, 80, 52
    segs = [(0, 70, '#dbe8f6', 'frame n−1'), (70, 200, '#dbe8f6', 'frame n'), (200, 250, '#f7dbe2', 'n+1 (partial)'), (250, 360, '#ffffff', 'free')]
    for a, b, col, lab in segs:
        a1, b1 = math.radians(a - 90), math.radians(b - 90)
        large = 1 if b - a > 180 else 0
        p = (f'M{cx + r1 * math.cos(a1):.1f},{cy + r1 * math.sin(a1):.1f} A{r1},{r1} 0 {large} 1 {cx + r1 * math.cos(b1):.1f},{cy + r1 * math.sin(b1):.1f} '
             f'L{cx + r2 * math.cos(b1):.1f},{cy + r2 * math.sin(b1):.1f} A{r2},{r2} 0 {large} 0 {cx + r2 * math.cos(a1):.1f},{cy + r2 * math.sin(a1):.1f} Z')
        s.path(p, fill=col, stroke='#6c9bd2', sw=0.9)
        m = math.radians((a + b) / 2 - 90)
        s.text(cx + (r1 + 14) * math.cos(m), cy + (r1 + 14) * math.sin(m) + 3, lab, size=6.5, anchor='middle', color='#333')

    def mark(deg, lab, col):
        m = math.radians(deg - 90)
        s.line(cx + (r2 - 6) * math.cos(m), cy + (r2 - 6) * math.sin(m), cx + (r1 + 4) * math.cos(m), cy + (r1 + 4) * math.sin(m), col, 1.6)
        s.text(cx + (r2 - 14) * math.cos(m), cy + (r2 - 14) * math.sin(m) + 3, lab, size=6.3, anchor='middle', color=col, weight=700)
    mark(40, 'A', C_RED)
    mark(95, 'B', C_GREEN)
    mark(250, 'W', C_DATA)
    s.text(cx, cy + 3, '4 KB ring', size=7.5, anchor='middle', weight=700, color='#333')
    s.text(cx, cy + 13, '32 768 bits', size=6.5, anchor='middle', color='#666')
    tx = 250
    lines = [('W', C_DATA, 'RES_WPTR: byte write pointer. The firmware copies each frame\'s main data words to 0x3000_1000 + (W mod 4 KB).'),
             ('A', C_RED, 'bit reader A (CPU): BS_POS = start of part2 of a granule/channel; a load from BS_GET + 4·n returns the next n bits.'),
             ('B', C_GREEN, 'bit reader B (Huffman): loaded from the descriptor (part3 start, part3 end) when the HUFF command starts.'),
             ('', '#555', 'Frame n starts at W(n) − 8·main_data_begin bits. Space check: W − min(A, B) ≤ 4 096 − 4 bytes, else RES_FULL.'),
             ('', '#555', 'The two readers use the second port of the RAM in turn (B has priority); each keeps a 64-bit window, refilled 32 bits at a time.')]
    y = 40
    for k, col, t in lines:
        if k:
            s.text(tx, y, k, size=8, weight=700, color=col)
        import textwrap
        for i, l in enumerate(textwrap.wrap(t, 88)):
            s.text(tx + 14, y + i * 10, l, size=7, color='#444')
        y += 10 * len(textwrap.wrap(t, 88)) + 8
    s.save(FIG + 'reservoir.svg')


# ---------------------------------------------------------------- Huffman decoder
def huffman():
    s = SVG(760, 260)
    s.box(10, 40, 120, 60, 'orange', 'bit window', ['64 bits, MSB = next bit', 'consume 0–32 / clock'], lsize=6.5)
    s.box(160, 30, 130, 80, 'pink', 'walker', ['node = table root', 'idx = peek(w) bits', 'entry = ROM[node + idx]', 'leaf? emit : node = ptr'], lsize=6.5)
    s.box(160, 130, 130, 50, 'pink', 'ROM entry (16 bit)', ['leaf: 1 · len · x · y', 'node: 0 · w · offset'], lsize=6.5, mono_lines=True)
    s.box(320, 30, 130, 80, 'pink', 'value stage', ['x ≥ 15: + linbits', 'sign bit per nonzero', 'pair → 2 values', 'quad → 4 values'], lsize=6.5)
    s.box(480, 30, 120, 80, 'pink', 'region control', ['line < reg1: table t0', 'line < reg2: table t1', 'line < 2·bv: table t2', 'then count1 A / B'], lsize=6.5)
    s.box(630, 30, 120, 80, 'yellow', 'to requantizer', ['FIFO 4 × (line, is)', 'zero fill to 576', 'NZ end per window'], lsize=6.5)
    s.arrow([(130, 70), (160, 70)], color=C_DATA)
    s.arrow([(290, 70), (320, 70)], color=C_DATA)
    s.arrow([(450, 70), (480, 70)], color=C_DATA)
    s.arrow([(600, 70), (630, 70)], color=C_DATA)
    s.arrow([(225, 110), (225, 130)], color=C_DATA, both=True)
    s.arrow([(385, 110), (385, 140), (70, 140), (70, 100)], color=C_RED, dash='3 2')
    s.label(330, 136, 'consumed bits', size=6.3, color=C_RED)
    s.arrow([(540, 110), (540, 160), (290, 160)], color=C_GRAY, dash='3 2')
    s.label(415, 156, 'table root', size=6.3, color=C_GRAY)
    # example table walk
    y = 196
    s.text(10, y, 'example with illustrative codes: a 6-bit codeword resolved in two table steps', size=7.5, color='#555', italic=True)
    steps = [('clock 1', 'peek 4 bits 0010 → ROM[root + 2] = node, w = 2', 'white'),
             ('clock 2', 'peek 2 bits 11 → ROM[ptr + 3] = leaf, len 2, (x, y)', 'pink'),
             ('same clock', 'consume 6 code bits + 2 sign bits (x ≠ 0, y ≠ 0)', 'yellow')]
    x = 10
    for a, b, k in steps:
        f, st, ink = PAL[k]
        s.rect(x, y + 8, 240, 34, f, st, sw=0.8, rx=2)
        s.text(x + 8, y + 21, a, size=7, weight=700, color=ink)
        s.text(x + 8, y + 34, b, size=6.6, color='#444')
        x += 248
    s.save(FIG + 'huffman.svg')


# ---------------------------------------------------------------- requantizer datapath
def requant():
    s = SVG(760, 250)
    s.box(10, 30, 110, 54, 'yellow', 'from Huffman', ['line, is (−8206…8206)'], lsize=6.5)
    s.box(150, 20, 140, 74, 'pink', '|is|^(4/3)', ['|is| < 1024: ROM[|is|]', 'else m = |is| >> k (256…511)', 'ROM[m] + Δ·frac (1 MAC)', 'k ∈ 2…5 → exponent + 4k/3'], lsize=6.5)
    s.box(150, 110, 140, 64, 'pink', 'band counter', ['line ≥ end[b] → b + 1', 'q[b] = gg − 210 − 8·sbg', '− (2|4)·(sf + pf·pretab)', 'from descriptor'], lsize=6.5)
    s.box(320, 50, 140, 74, 'pink', 'exponent', ['e = q + 4k/3 (twelfths)', 'm = e mod 12', 'sh = floor(e / 12)', '(a 2^(1/12) step = 0.5 dB)'], lsize=6.5)
    s.box(490, 30, 120, 54, 'pink', '× 2^(m/12)', ['12-entry s1.16 table', 'shared MAC'], lsize=6.5)
    s.box(490, 100, 120, 54, 'pink', 'shift, sign', ['>> sh, round', 'saturate to s3.20'], lsize=6.5)
    s.box(640, 60, 110, 64, 'yellow', 'spectral RAM', ['addr = buf·1152', '+ ch·576 + line', 'tap: |xr| → bin'], lsize=6.5)
    s.arrow([(120, 57), (150, 57)], color=C_DATA)
    s.arrow([(290, 57), (320, 80), (320, 87)], color=C_DATA)
    s.arrow([(290, 142), (320, 100)], color=C_DATA)
    s.arrow([(460, 72), (490, 57)], color=C_DATA)
    s.arrow([(550, 84), (550, 100)], color=C_DATA)
    s.arrow([(610, 127), (625, 127), (625, 92), (640, 92)], color=C_DATA)
    s.text(10, 200, 'xr = sign(is) · |is|^(4/3) · 2^(q/4),  q in quarter steps (1.5 dB). With |is|^(4/3) = M · 2^E (M in s1.20, E integer) and', size=7.5, color='#333', family=MONO)
    s.text(10, 214, '2^(q/4) · 2^(4k/3) = 2^((3q + 16k)/12), one 12-entry table covers both fractional powers, so every line costs one multiply.', size=7.5, color='#333', family=MONO)
    s.text(10, 232, 'Interpolation error for m ≥ 256 is below 1e-6 relative (−120 dB); |is| ≥ 1 024 occurs only in loud low-frequency lines.', size=7.2, color='#666', italic=True)
    s.save(FIG + 'requant.svg')


# ---------------------------------------------------------------- stereo + alias
def stereo_alias():
    s = SVG(760, 230)
    # MS butterfly
    s.text(10, 16, 'M/S stereo, per line', size=7.5, weight=700, color='#333')
    s.box(10, 30, 60, 30, 'pink', 'M = xr[0][k]', [], tsize=7)
    s.box(10, 90, 60, 30, 'lav', 'S = xr[1][k]', [], tsize=7)
    s.circle(130, 45, 9, '#fff', C_DATA); s.text(130, 48, '+', size=9, anchor='middle')
    s.circle(130, 105, 9, '#fff', C_DATA); s.text(130, 108, '−', size=9, anchor='middle')
    s.arrow([(70, 45), (121, 45)], C_DATA); s.arrow([(70, 105), (121, 105)], C_DATA)
    s.arrow([(70, 45), (122, 100)], C_DATA); s.arrow([(70, 105), (122, 50)], C_DATA)
    s.box(160, 32, 60, 26, 'gray', '× √½', [], tsize=7.5); s.box(160, 92, 60, 26, 'gray', '× √½', [], tsize=7.5)
    s.arrow([(139, 45), (160, 45)], C_DATA); s.arrow([(139, 105), (160, 105)], C_DATA)
    s.box(240, 30, 56, 30, 'pink', 'L', [], tsize=8); s.box(240, 90, 56, 30, 'lav', 'R', [], tsize=8)
    s.arrow([(220, 45), (240, 45)], C_DATA); s.arrow([(220, 105), (240, 105)], C_DATA)
    s.text(10, 146, 'band table, one entry per sfb (and window):', size=7, color='#555')
    s.text(10, 158, 'mode LR | MS | IS, kL, kR (s1.16)', size=7, color='#555', family=MONO)
    s.text(10, 170, 'IS: L = kL·xr[0], R = kR·xr[0]; firmware computes', size=7, color='#555')
    s.text(10, 182, 'kL, kR after HUFF ch1 reports NZ_END (is_pos, LSF).', size=7, color='#555')
    s.text(10, 194, '2 reads + 2 writes per line on the dual-port RAM:', size=7, color='#555')
    s.text(10, 206, '576 lines in ≈ 1 200 clocks.', size=7, color='#555')
    # alias butterflies
    x0 = 360
    s.text(x0, 16, 'alias reduction across a subband boundary (sb−1 | sb), 8 butterflies', size=7.5, weight=700, color='#333')
    for i in range(8):
        xa = x0 + 160 - (i + 1) * 18
        xb = x0 + 160 + i * 18
        s.rect(xa, 36, 16, 20, '#f7dbe2', '#c84063', sw=0.6, rx=1)
        s.rect(xb, 36, 16, 20, '#e4dff0', '#8d7fb8', sw=0.6, rx=1)
        s.text(xa + 8, 50, str(17 - i), size=6, anchor='middle')
        s.text(xb + 8, 50, str(i), size=6, anchor='middle')
        yy = 70 + i * 5
        s.path(f'M{xa + 8},{56} L{xa + 8},{yy} L{xb + 8},{yy} L{xb + 8},{56}', stroke=PAL['blue'][1], sw=0.7)
    s.text(x0 + 160, 30, '|', size=10, anchor='middle', color=C_RED)
    s.text(x0 + 80, 31, 'subband sb−1 (lines 0–17)', size=6.3, anchor='middle', color='#7a1c38')
    s.text(x0 + 240, 31, 'subband sb', size=6.3, anchor='middle', color='#382c6b')
    s.text(x0, 130, "bu' = bu·cs[i] − bd·ca[i]     bd' = bd·cs[i] + bu·ca[i]", size=7.5, family=MONO, color='#333')
    s.text(x0, 144, 'cs[i] = 1/√(1 + c[i]²),  ca[i] = c[i]/√(1 + c[i]²)', size=7.5, family=MONO, color='#333')
    s.text(x0, 158, 'c = −0.6, −0.535, −0.33, −0.185, −0.095, −0.041, −0.0142, −0.0037', size=7, family=MONO, color='#555')
    s.text(x0, 176, '31 boundaries × 8 butterflies × 4 MAC = 992 clocks per channel.', size=7, color='#555')
    s.text(x0, 188, 'Skipped for short blocks; only the sb 0 | 1 boundary for mixed blocks.', size=7, color='#555')
    s.save(FIG + 'stereo_alias.svg')


# ---------------------------------------------------------------- IMDCT windows plot
def imdct_win():
    s = SVG(760, 220)
    def win(bt):
        w = []
        for i in range(36):
            if bt == 0:
                v = math.sin(math.pi / 36 * (i + 0.5))
            elif bt == 1:
                v = math.sin(math.pi / 36 * (i + 0.5)) if i < 18 else (1 if i < 24 else (math.sin(math.pi / 12 * (i - 18 + 0.5)) if i < 30 else 0))
            elif bt == 3:
                v = 0 if i < 6 else (math.sin(math.pi / 12 * (i - 6 + 0.5)) if i < 12 else (1 if i < 18 else math.sin(math.pi / 36 * (i + 0.5))))
            w.append(v)
        return w
    names = [(0, 'type 0: normal (long)', 'blue'), (1, 'type 1: start', 'green'), (2, 'type 2: 3 short', 'pink'), (3, 'type 3: stop', 'orange')]
    for j, (bt, n, k) in enumerate(names):
        x0, y0, W, H = 14 + j * 186, 30, 170, 90
        s.rect(x0, y0, W, H, '#fafafa', '#ddd', sw=0.6, rx=2)
        s.text(x0 + W / 2, y0 - 8, n, size=7.5, weight=700, anchor='middle', color=PAL[k][2])
        if bt == 2:
            for wdx in range(3):
                pts = []
                for i in range(12):
                    v = math.sin(math.pi / 12 * (i + 0.5))
                    xi = x0 + (6 + 6 * wdx + i + 0.5) * W / 36
                    pts.append(f'{xi:.1f},{y0 + H - 6 - v * (H - 14):.1f}')
                s.raw(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{PAL[k][1]}" stroke-width="1.4"/>')
        else:
            pts = [f'{x0 + (i + 0.5) * W / 36:.1f},{y0 + H - 6 - v * (H - 14):.1f}' for i, v in enumerate(win(bt))]
            s.raw(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{PAL[k][1]}" stroke-width="1.4"/>')
        s.line(x0 + W / 2, y0 + 4, x0 + W / 2, y0 + H - 2, '#bbb', 0.6, dash='2 2')
        s.text(x0 + 4, y0 + H + 10, '0', size=6, color='#888')
        s.text(x0 + W - 4, y0 + H + 10, '35', size=6, anchor='end', color='#888')
    s.text(14, 150, 'IMDCT:  z[i] = Σ_{k=0..17} X[k] · cos(π/72 · (2i + 19)(2k + 1)),  i = 0…35.  Only 18 outputs are distinct:', size=7.5, family=MONO, color='#333')
    s.text(14, 164, 'z[9..17] = −z[8..0] and z[27..35] = z[26..18]. The 18 × 18 cosine table (324 words) is shared by every subband.', size=7.5, family=MONO, color='#333')
    s.text(14, 178, 'out[i] = w[i]·z[i] + ov[sb][i] (i < 18);  ov[sb][i] = w[i+18]·z[i+18];  odd sb: negate odd out[i] (frequency inversion).', size=7.5, family=MONO, color='#333')
    s.text(14, 198, 'Short blocks: three 12-point IMDCTs (6 × 6 distinct MAC each) placed at offsets 6, 12, 18 of the 36-sample window.', size=7.2, color='#666', italic=True)
    s.save(FIG + 'imdct_win.svg')


# ---------------------------------------------------------------- polyphase synthesis
def synth():
    s = SVG(760, 280)
    s.box(10, 40, 100, 70, 'yellow', 'S[k], k = 0…31', ['one time slot:', 'sample s of every', 'subband (after IMDCT)'], lsize=6.5)
    s.box(140, 30, 160, 90, 'lav', 'matrixing', ['C[m] = Σ_k cos(m(2k+1)π/64)·S[k]', 'm = 0…31  (32 × 32 MAC)', 'V[0..63] follows from C by', 'symmetry: V[j] = C[16+j],', 'V[32−j] = −V[j], V[16] = 0, …'], lsize=6.5)
    s.box(330, 30, 170, 90, 'lav', 'U RAM (per channel)', ['16 slots × 32 C values', 'circular, newest at slot t', '1 024 × 24 bit for 2 channels', '(half of the classic V[1024])'], lsize=6.5)
    s.box(530, 30, 220, 90, 'lav', 'window and sum', ['pcm[j] = Σ_{i=0..15} D[32i + j] ·', '    V_{t−i}[ j + 32·(i mod 2) ]', '16 MAC per sample, 512 per slot', 'V from C through an index/sign map'], lsize=6.5)
    s.arrow([(110, 75), (140, 75)], color=C_DATA)
    s.arrow([(300, 75), (330, 75)], color=C_DATA)
    s.arrow([(500, 75), (530, 75)], color=C_DATA)
    # D window plot
    x0, y0, W, H = 30, 160, 700, 90
    s.rect(x0, y0, W, H, '#fafafa', '#ddd', sw=0.6, rx=2)
    # approximate synthesis window shape: prototype low-pass (sinc · window) with alternating sign per 64 block
    pts = []
    for n in range(512):
        t = (n - 256) / 32.0
        h = (math.sin(math.pi * t / 2) / (math.pi * t / 2) if t != 0 else 1.0) * (0.5 + 0.5 * math.cos(math.pi * (n - 256) / 256))
        sign = -1 if (n // 64) % 2 == 1 else 1
        v = h * sign * 1.144
        pts.append(f'{x0 + n * W / 512:.1f},{y0 + H / 2 - v * (H / 2 - 6) / 1.2:.1f}')
    s.raw(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{C_RED}" stroke-width="1"/>')
    s.line(x0, y0 + H / 2, x0 + W, y0 + H / 2, '#ccc', 0.5)
    for b in range(1, 8):
        s.line(x0 + b * 64 * W / 512, y0 + 2, x0 + b * 64 * W / 512, y0 + H - 2, '#ddd', 0.5, dash='2 2')
    s.text(x0 + W / 2, y0 - 6, 'synthesis window D[0..511] as used by the hardware (sign of every second 64-block folded in; illustration)', size=7, anchor='middle', color='#555', italic=True)
    s.text(x0, y0 + H + 14, 'per granule and channel: 18 slots × (1 024 + 512) = 27.6 k MAC; D (512) + cos (128) + IMDCT tables share one 1K × 18 coefficient ROM', size=7.2, color='#555')
    s.save(FIG + 'synth.svg')


# ---------------------------------------------------------------- MAC datapath and formats
def mac():
    s = SVG(760, 230)
    s.box(10, 30, 110, 40, 'yellow', 'a: sample', ['s3.20 (24 bit)'], lsize=6.5)
    s.box(10, 86, 110, 40, 'gray', 'b: coefficient', ['s0.17 / s1.16 (18 bit)'], lsize=6.5)
    s.box(160, 50, 110, 56, 'lav', '24 × 18', ['multiplier (DSP)', 'product 42 bit', '1 pipeline reg'], lsize=6.5)
    s.box(300, 50, 110, 56, 'lav', 'accumulate', ['48-bit, clear on', 'first term', 'sign/negate input'], lsize=6.5)
    s.box(440, 50, 120, 56, 'lav', 'round, saturate', ['>> F (17 or 16)', 'to s3.20', 'or PCM: >> 5 → s0.15'], lsize=6.5)
    s.box(590, 50, 150, 56, 'yellow', 'result', ['spectral / overlap / U RAM', 'or 16-bit PCM'], lsize=6.5)
    s.arrow([(120, 50), (160, 70)], C_DATA); s.arrow([(120, 106), (160, 88)], C_DATA)
    s.arrow([(270, 78), (300, 78)], C_DATA); s.arrow([(410, 78), (440, 78)], C_DATA); s.arrow([(560, 78), (590, 78)], C_DATA)
    s.path('M355,106 L355,124 L290,124 L290,90 L300,90', stroke=C_DATA, sw=1)
    fm = [('s3.20 sample', 24, 'yellow', 'range ±8, resolution 2^-20 (−120 dB)'),
          ('s0.17 cos / window', 18, 'gray', '|c| < 1'),
          ('s1.16 D, 2^(m/12), √½', 18, 'gray', 'D[256] = 1.144'),
          ('accumulator', 48, 'lav', '24 + 18 product + 6 guard bits'),
          ('PCM', 16, 'orange', 's0.15, clip at ±1.0')]
    y = 146
    for n, b, k, note in fm:
        f, st, ink = PAL[k]
        s.text(130, y + 10, n, size=7, anchor='end', color='#333')
        s.rect(140, y, b * 7, 13, f, st, sw=0.7, rx=0)
        s.text(140 + b * 3.5, y + 10, f'{b}', size=6.5, anchor='middle', color=ink, weight=700)
        s.text(150 + b * 7, y + 10, note, size=6.6, color='#666')
        y += 16
    s.save(FIG + 'mac.svg')


# ---------------------------------------------------------------- buffer scoreboard
def pingpong():
    s = SVG(760, 200)
    s.box(10, 60, 120, 60, 'pink', 'SPE', ['writes buffer w', 'COMMIT: FULL[w] = 1', 'w ← !w'], lsize=6.5)
    s.box(200, 20, 160, 56, 'yellow', 'buffer A', ['gr g: ch0 576 + ch1 576', 'FULL[A]'], lsize=6.5)
    s.box(200, 104, 160, 56, 'yellow', 'buffer B', ['gr g+1', 'FULL[B]'], lsize=6.5)
    s.box(430, 60, 120, 60, 'lav', 'SYN', ['reads buffer r when', 'FULL[r]; at the end', 'FULL[r] = 0, r ← !r'], lsize=6.5)
    s.box(610, 60, 140, 60, 'orange', 'PCM FIFO', ['SYN waits while', 'free < 32 pairs'], lsize=6.5)
    s.arrow([(130, 80), (200, 48)], C_DATA); s.arrow([(130, 100), (200, 132)], C_DATA)
    s.arrow([(360, 48), (430, 80)], C_DATA); s.arrow([(360, 132), (430, 100)], C_DATA)
    s.arrow([(550, 90), (610, 90)], C_DATA)
    s.text(380, 186, 'A HUFF command whose target buffer is still FULL waits; the IMDCT output overwrites the spectral lines in place, then the overlap RAM holds the tails.', size=6.8, anchor='middle', color='#555', italic=True)
    s.save(FIG + 'pingpong.svg')


if __name__ == '__main__':
    frame(); chain(); cost(); l3d(); reservoir(); huffman(); requant(); stereo_alias(); imdct_win(); synth(); mac(); pingpong()
