"""Peripheral figures: audio, SDRAM, display, SD, GPIO, register layouts."""
from figlib import *

FIG = 'fig/'


def audio():
    s = SVG(760, 230)
    s.region(8, 8, 300, 214, 'green', 'clk_sys')
    s.region(316, 8, 436, 214, 'orange', 'clk_aud (22.5792 / 24.576 MHz)', label_right=True)
    s.box(20, 40, 120, 60, 'lav', 'SYN PCM port', ['32 stereo pairs / slot', 'push when free ≥ 32'], lsize=6.5)
    s.box(170, 30, 230, 80, 'orange', 'PCM FIFO 1 024 × 32', ['dual-clock BSRAM {L16, R16}', 'Gray-coded pointers,', '2-flop synchronisers each way', 'LEVEL, UNDERRUN count in clk_sys'], lsize=6.5)
    s.arrow([(140, 70), (170, 70)], C_DATA)
    s.box(430, 30, 140, 80, 'orange', 'volume / mute', ['L·gL, R·gR (Q1.15)', 'ramp 1/16 dB per sample', 'mute → 0 in 2 ms', 'mono mix option'], lsize=6.5)
    s.arrow([(400, 70), (430, 70)], C_DATA)
    s.box(600, 30, 140, 80, 'orange', 'I2S serializer', ['BCK = clk_aud / D', '64 BCK per frame', 'I2S | left- | right-just.', '16 or 24 bit in 32 slots'], lsize=6.5)
    s.arrow([(570, 70), (600, 70)], C_DATA)
    s.box(600, 140, 140, 66, 'cyan', 'pins', ['56 HP_BCK, 55 HP_WS', '54 HP_DIN, 51 PA_EN', 'ext. codec: MCLK, BCK,', 'LRCK, DIN (header)'], lsize=6.5)
    s.arrow([(670, 110), (670, 140)], C_DATA)
    s.box(20, 140, 120, 66, 'green', 'AUD registers', ['CTRL, FMT, DIV', 'VOL_L, VOL_R', 'LEVEL, SAMPLES', 'PEAK_L/R'], lsize=6.5)
    s.box(170, 140, 230, 66, 'green', 'synchronised status', ['SAMPLES: frames sent (for the clock)', 'PEAK_L/R: max |x| since last read', 'UNDERRUN: FIFO empty at an LRCK edge'], lsize=6.5)
    s.box(430, 140, 140, 66, 'orange', 'clock select', ['FAM 0: pin 11', 'FAM 1: pin 13', 'FAM 2: NCO on clk_sys'], lsize=6.5)
    s.arrow([(140, 173), (170, 173)], C_DATA, both=True)
    s.save(FIG + 'audio.svg')


def sdram():
    s = SVG(760, 250)
    s.box(10, 30, 130, 44, 'blue', 'display fetch', ['P0 · highest · 240 words/line'], lsize=6.5)
    s.box(10, 84, 130, 44, 'blue', 'blitter', ['P1 · bursts of ≤ 64 words'], lsize=6.5)
    s.box(10, 138, 130, 44, 'pink', 'CPU', ['P2 · 1 word, write buffer'], lsize=6.5)
    s.box(10, 192, 130, 44, 'gray', 'refresh timer', ['every 7.8 µs (421 clocks)'], lsize=6.5)
    s.box(190, 60, 150, 120, 'orange', 'arbiter', ['fixed priority, but', 'a burst is never split', 'P0 deadline: line t−1', 'refresh between bursts', 'open-row policy: none', '(precharge after burst)'], lsize=6.5)
    for y in (52, 106, 160, 214):
        s.arrow([(140, y), (190, 120 + (y - 133) * 0.4)], C_DATA)
    s.box(390, 60, 170, 120, 'orange', 'command engine', ['INIT: 200 µs, PALL, 8 × REF,', 'MRS (CL 2, BL 1)', 'ACT → tRCD 2 → RD/WR × n', 'one column per clock', 'PRE after tWR 2, tRP 2', 'read data 2 clocks after RD'], lsize=6.5)
    s.arrow([(340, 120), (390, 120)], C_DATA)
    s.box(610, 50, 140, 140, 'cyan', 'SDRAM 2M × 32', ['4 banks', '2 048 rows (A10:0)', '256 columns (A7:0)', 'row = 1 KB', 'CL 2 at 54 MHz', 'clock: CLKOUTP'], lsize=6.5)
    s.arrow([(560, 120), (610, 120)], C_ORANGE, both=True)
    s.text(380, 214, 'address = { bank[1:0] = addr[11:10], row[10:0] = addr[22:12], column[7:0] = addr[9:2] }', size=7.2, anchor='middle', family=MONO, color='#333')
    s.text(380, 230, 'one framebuffer line = one 1 KB row; consecutive lines fall in different banks', size=7, anchor='middle', color='#666', italic=True)
    s.save(FIG + 'sdram.svg')


def display():
    s = SVG(760, 300)
    s.box(10, 30, 120, 60, 'gray', 'timing', ['pix_ce = clk_sys/6', 'h 525, v 286', 'x, y, DE, HS, VS'], lsize=6.5)
    s.box(10, 110, 120, 70, 'orange', 'line fetch', ['line y+1 → line buffer', 'during line y', 'FB_BASE latched at VS', '(double buffering)'], lsize=6.5)
    s.box(160, 110, 120, 70, 'blue', 'line buffer', ['2 × 512 × 16', '1 BSRAM', 'ping-pong'], lsize=6.5)
    s.arrow([(130, 145), (160, 145)], C_DATA)
    s.box(160, 200, 120, 80, 'blue', 'L0: framebuffer', ['RGB565 from SDRAM', 'wallpaper, panels', 'icons, big digits', 'drawn by the blitter'], lsize=6.5)
    s.arrow([(220, 180), (220, 200)], C_DATA)
    s.box(310, 20, 140, 80, 'lav', 'L1: visualizer', ['32 bars in a window', 'height, peak per bar', 'gradient LUT 64 × 16', 'decay + peak hold / frame'], lsize=6.5)
    s.box(310, 110, 140, 80, 'pink', 'L2: text', ['60 × 17 cells of 8 × 16', 'cell = glyph, fg, bg', 'font ROM 256 glyphs', 'row scroll (marquee)'], lsize=6.5)
    s.box(310, 200, 140, 80, 'green', 'L3: cursor / OSD', ['one 32 × 32 sprite', '2 bpp, 3 colours', 'volume / seek popups', '(from SDRAM at VS)'], lsize=6.5)
    s.box(490, 90, 120, 110, 'yellow', 'compositor', ['L0 under all', 'L1 opaque bars', 'L2 fg opaque,', 'bg: none | solid | 50 %', 'L3 on top', '→ RGB565'], lsize=6.5)
    for y in (60, 150, 240):
        s.arrow([(450, y), (490, 145 + (y - 150) * 0.3)], C_DATA)
    s.arrow([(280, 240), (300, 240), (300, 290), (480, 290), (480, 175), (490, 175)], C_DATA)
    s.box(640, 100, 110, 90, 'cyan', 'LCD pins', ['R[4:0] G[5:0] B[4:0]', 'DE, HS, VS', 'DCLK = 9 MHz', 'registered outputs'], lsize=6.5)
    s.arrow([(610, 145), (640, 145)], C_DATA)
    s.arrow([(130, 60), (290, 60), (290, 40), (310, 40)], C_GRAY, dash='3 2')
    s.label(210, 56, 'x, y', size=6.3)
    s.text(380, 12, 'all layers run on clk_sys with pix_ce; one pixel per enable, 5 enables of slack per pixel', size=6.8, anchor='middle', color='#666', italic=True)
    s.save(FIG + 'display.svg')


def vis():
    s = SVG(760, 220)
    x0, y0, W, H = 20, 20, 360, 150
    s.rect(x0, y0, W, H, '#0f1226', '#333', sw=1, rx=3)
    import math, random
    random.seed(3)
    n = 32
    bw = (W - 20) / n
    for i in range(n):
        lvl = 0.25 + 0.6 * math.exp(-((i - 6) / 7) ** 2) + 0.25 * math.exp(-((i - 20) / 4) ** 2) + random.uniform(-0.05, 0.08)
        lvl = max(0.05, min(0.95, lvl))
        h = lvl * (H - 20)
        bx = x0 + 10 + i * bw
        segs = int(h / 4)
        for k in range(segs):
            t = k / ((H - 20) / 4)
            r = int(0x30 + t * (0xe0 - 0x30)); g = int(0xd0 - t * 0x90); b = int(0xe0 - t * 0x40)
            s.rect(bx, y0 + H - 10 - (k + 1) * 4 + 1, bw - 2.5, 3, f'#{r:02x}{g:02x}{b:02x}', 'none', sw=0, rx=0)
        pk = h + 6 + random.uniform(0, 10)
        s.rect(bx, y0 + H - 10 - pk, bw - 2.5, 2, '#ffffff', 'none', sw=0, rx=0)
    s.text(x0 + W / 2, y0 + H + 14, 'visualizer window (layer L1), 32 bars, segment mask on, peak caps', size=7, anchor='middle', color='#555', italic=True)
    tx = 410
    rows = [('input', 'L3D tap: 32 bins of Σ|xr| per granule (L+R) → VIS_IN[0..31], written at COMMIT'),
            ('level', 'lvl = 8·log2(bin) − OFFSET (≈ 0.75 dB per step), clamped to 0…63'),
            ('smooth', 'once per frame: h = max(lvl, h − DECAY); peak = max(peak, h), held HOLD frames, then − PDECAY'),
            ('draw', 'x → bar = (x − X0) / BW; inside the bar if y ≥ Y1 − h·H/64; colour = GRAD[y − Y0]'),
            ('style', 'SEGMENT: every 4th row dark; GAP pixels between bars; peak cap 2 rows, colour PEAKC'),
            ('cost', '32 × 2 registers of 6 bits, one 64 × 16 gradient LUT, one comparator per pixel')]
    y = 34
    for a, b in rows:
        s.text(tx, y, a, size=7.5, weight=700, color='#382c6b')
        import textwrap
        for i, l in enumerate(textwrap.wrap(b, 62)):
            s.text(tx + 48, y + i * 10, l, size=7, color='#444')
        y += 10 * len(textwrap.wrap(b, 62)) + 8
    s.save(FIG + 'vis.svg')


def sdcard():
    s = SVG(760, 220)
    s.box(10, 40, 120, 70, 'green', 'registers', ['CTRL, DIV, CS', 'DATA (byte)', 'CMD, ARG, RESP', 'STATUS'], lsize=6.5)
    s.box(160, 30, 150, 90, 'green', 'command engine', ['48-bit frame + CRC7', 'wait R1 (≤ 8 bytes)', 'R3/R7: + 4 bytes', 'busy wait on MISO'], lsize=6.5)
    s.box(340, 30, 150, 90, 'green', 'block engine', ['wait token 0xFE', '512 data bytes', 'CRC16 check', 'timeout 100 ms'], lsize=6.5)
    s.box(520, 30, 100, 90, 'green', 'SPI shifter', ['mode 0', 'SCK = clk/(2·(DIV+1))', '397 kHz init', '13.5 MHz run'], lsize=6.5)
    s.box(650, 30, 100, 90, 'cyan', 'TF card', ['83 SCK', '82 MOSI (CMD)', '84 MISO (DAT0)', '81 CS (DAT3)'], lsize=6.5)
    s.box(340, 140, 150, 60, 'yellow', 'sector buffer', ['512 B (+ 3 spare)', 'CPU reads 32-bit words', 'from 0x2200_0400'], lsize=6.5)
    for x in ((130, 160), (310, 340), (490, 520), (620, 650)):
        s.arrow([(x[0], 75), (x[1], 75)], C_DATA, both=True)
    s.arrow([(415, 120), (415, 140)], C_DATA)
    s.text(10, 140, 'one sector read (CMD17):', size=7, weight=700, color='#333')
    s.text(10, 152, 'CMD 8 + R1 1–8 + token ≤ ~100 +', size=7, color='#555')
    s.text(10, 164, '512 + 2 CRC bytes ≈ 530 bytes', size=7, color='#555')
    s.text(10, 176, '= 4 240 SCK at 13.5 MHz ≈ 0.31 ms', size=7, color='#555')
    s.text(10, 188, '128 kbit/s needs 31 sectors/s: 1 %', size=7, color='#555')
    s.save(FIG + 'sdcard.svg')


def gpio():
    s = SVG(760, 170)
    s.box(10, 20, 110, 56, 'cyan', 'S1, S2', ['pins 88, 87', 'active high'], lsize=6.5)
    s.box(10, 90, 110, 56, 'cyan', 'KY-040', ['CLK 20, DT 19, SW 18', 'pull-ups'], lsize=6.5)
    s.box(150, 20, 140, 56, 'green', 'sync + debounce', ['2 flops, 5 ms stable', 'press / release events'], lsize=6.5)
    s.box(150, 90, 140, 56, 'green', 'quadrature decoder', ['4 states, ±1 per detent', 'signed 8-bit counter'], lsize=6.5)
    s.box(320, 20, 140, 126, 'green', 'GPIO registers', ['KEYS: level', 'KEY_EV: press, release,', '  long (> 600 ms) W1C', 'ENC: count (read clears)', 'LED[5:0] (active low)', 'RGB: WS2812 colour'], lsize=6.5)
    s.arrow([(120, 48), (150, 48)], C_DATA); s.arrow([(120, 118), (150, 118)], C_DATA)
    s.arrow([(290, 48), (320, 48)], C_DATA); s.arrow([(290, 118), (320, 118)], C_DATA)
    s.box(490, 20, 120, 56, 'green', 'LED driver', ['LED 0–2 on 15–17', '(3–5 if no encoder)'], lsize=6.5)
    s.box(490, 90, 120, 56, 'green', 'WS2812 driver', ['24 bits GRB', '0: 0.35/0.8 µs, 1: 0.7/0.6'], lsize=6.5)
    s.box(640, 90, 110, 56, 'cyan', 'WS2812', ['pin 79'], lsize=6.5)
    s.arrow([(460, 48), (490, 48)], C_DATA); s.arrow([(460, 118), (490, 118)], C_DATA); s.arrow([(610, 118), (640, 118)], C_DATA)
    s.save(FIG + 'gpio.svg')


# ------------------------------------------------------------ registers
def regs():
    regfig(FIG + 'r_l3d_ctrl.svg', [(31, 24, 'reserved', '', None), (23, 16, 'IRQ_EN[7:0]', 'RW', 'blue'),
                                     (15, 8, 'reserved', '', None), (7, 4, 'reserved', '', None), (3, 3, 'DITHER', 'RW', 'yellow'),
                                     (2, 2, 'AUTO_SYN', 'RW', 'green'), (1, 1, 'FLUSH', 'W1', 'pink'), (0, 0, 'RESET', 'W1', 'pink')])
    regfig(FIG + 'r_l3d_status.svg', [(31, 28, 'FIFO_FREE', 'R', 'gray'), (27, 26, 'FULL[B:A]', 'R', 'yellow'), (25, 24, 'reserved', '', None),
                                       (23, 16, 'ERR[7:0]', 'R/W1C', 'pink'), (15, 8, 'DONE[7:0]', 'R/W1C', 'green'),
                                       (7, 4, 'SPE_OP', 'R', 'lav'), (3, 3, 'RFUL', 'R', 'orange'), (2, 2, 'SYN', 'R', 'lav'), (1, 1, 'SPE', 'R', 'pink'), (0, 0, 'IDLE', 'R', 'green')])
    regfig(FIG + 'r_l3d_cmd.svg', [(31, 28, 'OP', 'W', 'pink'), (27, 24, 'reserved', '', None), (23, 16, 'ARG[7:0]', 'W', 'yellow'),
                                    (15, 4, 'reserved', '', None), (3, 2, 'CH', 'W', 'lav'), (1, 0, 'SLOT', 'W', 'gray')])
    regfig(FIG + 'r_desc0.svg', [(31, 30, 'BT', '', 'blue'), (29, 29, 'MIX', '', 'blue'), (28, 28, 'C1T', '', 'yellow'), (27, 23, 'T0', '', 'pink'),
                                  (22, 18, 'T1', '', 'pink'), (17, 13, 'T2', '', 'pink'), (12, 12, 'CH', '', 'lav'), (11, 9, 'res.', '', None), (8, 0, 'BIG_VALUES', '', 'green')])
    regfig(FIG + 'r_gain.svg', [(31, 27, 'reserved', '', None), (26, 22, 'BIN', '', 'cyan'), (21, 20, 'WIN', '', 'lav'), (19, 10, 'Q (signed)', '', 'pink'), (9, 0, 'END_LINE', '', 'yellow')])
    regfig(FIG + 'r_cell.svg', [(15, 8, 'GLYPH', '', 'pink'), (7, 4, 'FG', '', 'blue'), (3, 0, 'BG (0 = none)', '', 'gray')], rows=[(15, 0)])
    regfig(FIG + 'r_aud_ctrl.svg', [(31, 17, 'reserved', '', None), (16, 16, 'SRC', 'RW', 'lav'), (15, 10, 'DIV/2 (4…24)', 'RW', 'orange'), (9, 8, 'FAM', 'RW', 'orange'),
                                     (7, 6, 'FMT', 'RW', 'yellow'), (5, 5, 'W24', 'RW', 'yellow'), (4, 4, 'MONO', 'RW', 'blue'),
                                     (3, 3, 'MUTE', 'RW', 'pink'), (2, 2, 'PA_EN', 'RW', 'green'), (1, 1, 'FLUSH', 'W1', 'gray'), (0, 0, 'RUN', 'RW', 'green')])
    regfig(FIG + 'r_blit.svg', [(31, 28, 'OP', 'W', 'pink'), (27, 24, 'ROP', 'W', 'lav'), (23, 0, 'ARG (op specific)', 'W', 'yellow')])


if __name__ == '__main__':
    audio(); sdram(); display(); vis(); sdcard(); gpio(); regs()
