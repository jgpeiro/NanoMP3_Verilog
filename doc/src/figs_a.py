"""System-level figures: cover art, system, board, clocks, address map, memory budgets."""
import math
from figlib import *

FIG = 'fig/'


# ---------------------------------------------------------------- cover art
def cover():
    s = SVG(560, 300, bg=None)
    W = '#ffffff'
    # spectrum bars
    import random
    random.seed(7)
    n = 40
    for i in range(n):
        x = 8 + i * 13.6
        h = 18 + 95 * math.exp(-((i - 9) / 11.0) ** 2) + 40 * math.exp(-((i - 26) / 6.0) ** 2) + random.uniform(0, 22)
        s.rect(x, 150 - h, 9, h, W, 'none', sw=0, rx=1, opacity=0.85)
        s.rect(x, 150 - h - 7, 9, 2.2, W, 'none', sw=0, rx=0, opacity=0.95)
    s.line(0, 152, 560, 152, W, 0.8)
    # waveform (synthesised PCM)
    pts = []
    for k in range(0, 561, 2):
        t = k / 560
        y = 215 + 26 * math.sin(2 * math.pi * 5.3 * t) * math.exp(-((t - 0.4) / 0.35) ** 2) \
            + 9 * math.sin(2 * math.pi * 23 * t + 1) + 5 * math.sin(2 * math.pi * 61 * t)
        pts.append(f'{k},{y:.1f}')
    s.raw(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{W}" stroke-width="1.2" opacity="0.95"/>')
    # I2S lines
    y0 = 258
    bck = 'M0,%d' % (y0 + 8)
    x = 0
    while x < 560:
        bck += f' L{x},{y0+8} L{x},{y0} L{x+4},{y0} L{x+4},{y0+8} L{x+8},{y0+8}'
        x += 8
    s.path(bck, stroke=W, sw=0.8)
    ws = f'M0,{y0+30} L140,{y0+30} L140,{y0+20} L396,{y0+20} L396,{y0+30} L560,{y0+30}'
    s.path(ws, stroke=W, sw=0.9)
    for lab, yy in (('BCK', y0 + 7), ('LRCK', y0 + 29)):
        s.text(-6, yy, lab, size=6.5, anchor='end', color=W, family=MONO)
    s.text(-6, 214, 'PCM', size=6.5, anchor='end', color=W, family=MONO)
    s.text(-6, 120, 'xr[k]', size=6.5, anchor='end', color=W, family=MONO)
    s.save(FIG + 'cover.svg')


# ---------------------------------------------------------------- system
def system():
    s = SVG(780, 520)
    s.region(8, 8, 604, 504, 'gray', 'Sipeed Tang Nano 20K · GW2AR-LV18QN88C8/I7 FPGA')
    s.region(18, 26, 470, 404, 'green', 'clk_sys 54 MHz (rPLL from the 27 MHz crystal)')
    s.region(496, 318, 108, 112, 'orange', 'clk_aud (MS5351)', label_right=True)
    # CPU + firmware
    s.box(30, 44, 112, 66, 'pink', 'PicoRV32', ['RV32IMC, IRQ, counters', '54 MHz, reset at 0x0'])
    s.box(30, 120, 112, 92, 'white', 'Firmware (C)', ['FatFs (read-only)', 'frame + side-info parser', 'scalefactors, gains', 'player, GUI, shell'])
    # bus
    s.rect(152, 44, 18, 376, '#e4dff0', '#8d7fb8', sw=1, rx=2)
    s.text(163, 232, 'SoC bus · one master · decode on addr[31:28]', size=7, anchor='middle', color='#382c6b', rot=-90)
    s.arrow([(142, 76), (152, 76)], color=C_DATA, both=True)
    # column 1
    c1 = [('RAM 32 KB', 'yellow', ['0x0000_0000 · code + data', '4 byte-lane BSRAM banks'], 44, 46),
          ('SYS', 'green', ['0x2000_0000 · ID, timer', 'IRQ, clock monitor'], 98, 42),
          ('UART', 'green', ['0x2100_0000 · 115200 8N1', 'RX/TX FIFOs 64 B'], 158, 42),
          ('SD (SPI)', 'green', ['0x2200_0000 · block engine', 'CRC7/16, 512 B buffer'], 218, 42),
          ('GPIO', 'green', ['0x2300_0000 · S1 S2, encoder', 'LEDs, WS2812'], 278, 42)]
    for (t, k, l, y, h) in c1:
        s.box(182, y, 124, h, k, t, l)
        s.arrow([(170, y + h / 2), (182, y + h / 2)], color=C_DATA, both=True)
    # column 2
    s.box(318, 44, 158, 46, 'blue', 'Display', ['0x2400_0000 · 480×272 timing, FB fetch', 'text layer, visualizer, blitter'])
    s.box(318, 100, 158, 46, 'orange', 'SDRAM controller', ['0x1000_0000 · 8 MB · CL2', '3-port arbiter, refresh'])
    s.arrow([(170, 154), (176, 154), (176, 150), (312, 150), (312, 130), (318, 130)], color=C_DATA, both=True)
    s.arrow([(380, 90), (380, 100)], color=C_ORANGE, both=True)
    s.label(404, 98, 'line fetch, blits', size=6, anchor='start', color='#7d420c')
    # L3 decoder region
    s.region(178, 330, 306, 94, 'pink', 'L3D: Layer III decoder · 0x3000_0000')
    s.box(186, 346, 70, 36, 'yellow', 'Reservoir', ['4 KB, 2 bit readers'], tsize=7.5, lsize=6.3)
    s.box(186, 386, 70, 32, 'gray', 'Descriptors', ['4 slots + cmd FIFO'], tsize=7.5, lsize=6.3)
    s.box(264, 346, 84, 72, 'pink', 'SPE', ['Huffman', 'requantizer', 'stereo, alias', 'spectrum taps'], tsize=8, lsize=6.5)
    s.box(356, 346, 50, 72, 'yellow', 'Spectral', ['ping-pong', '2 × 2 × 576'], tsize=7.2, lsize=6.2)
    s.box(414, 346, 62, 72, 'pink', 'SYN', ['IMDCT', 'overlap-add', 'polyphase', 'filterbank'], tsize=8, lsize=6.5)
    s.arrow([(256, 364), (264, 364)], color=C_DATA)
    s.arrow([(348, 382), (356, 382)], color=C_DATA)
    s.arrow([(406, 382), (414, 382)], color=C_DATA)
    s.arrow([(170, 364), (186, 364)], color=C_DATA, both=True)
    s.arrow([(170, 402), (186, 402)], color=C_DATA, both=True)
    # audio
    s.box(486, 372, 52, 48, 'orange', 'PCM', ['FIFO 1K×32', 'async'], tsize=7.5, lsize=6.2)
    s.arrow([(476, 396), (486, 396)], color=C_DATA)
    s.box(546, 336, 52, 84, 'orange', 'I2S', ['serializer', 'volume', 'format', 'BCK = 64 fs'], tsize=8, lsize=6.2)
    s.arrow([(538, 396), (546, 396)], color=C_DATA)
    s.label(512, 368, 'CDC', size=6, color=C_RED, weight=700)
    # spectrum tap to display
    s.arrow([(306, 346), (306, 326), (482, 326), (482, 80), (476, 80)], color=C_GREEN, dash='3 2')
    s.label(400, 322, 'band levels → visualizer', size=6, color=C_GREEN)
    # clocks row
    s.box(30, 446, 110, 52, 'gray', '27 MHz crystal', ['pin 4'])
    s.box(150, 446, 150, 52, 'gray', 'rPLL', ['×2 → clk_sys 54 MHz', 'shifted copy → SDRAM clock'])
    s.box(310, 446, 120, 52, 'gray', 'Reset', ['power-on + PLL lock', 'S1+S2 long press'])
    s.box(440, 446, 160, 52, 'gray', 'Glitch-free clock mux', ['pin 11: 22.5792 MHz (44.1k)', 'pin 13: 24.576 MHz (48k, 32k)'])
    s.arrow([(140, 472), (150, 472)], color=C_GRAY)
    s.arrow([(520, 446), (520, 432)], color=C_ORANGE)
    # external parts
    ext = [('LCD 4.3"', ['480×272 RGB565', '40-pin FPC'], 40, 'cyan'),
           ('SDRAM 8 MB', ['2M × 32, in package', 'same die carrier'], 98, 'cyan'),
           ('BL616', ['USB-C: JTAG + UART', 'pins 69 / 70'], 156, 'cyan'),
           ('TF card', ['SPI mode', 'FAT16 / FAT32'], 214, 'cyan'),
           ('Keys, LEDs', ['S1 S2, KY-040', '6 LEDs, WS2812'], 272, 'cyan'),
           ('MAX98357A', ['I2S class-D amp', 'speaker (PA_EN)'], 372, 'cyan'),
           ('MS5351', ['clock generator', 'set by the BL616'], 446, 'cyan')]
    for (t, l, y, k) in ext:
        s.box(628, y, 140, 48, k, t, l)
    s.arrow([(476, 64), (628, 64)], color=C_DATA)
    s.label(560, 60, 'RGB, HS, VS, DE, DCLK', size=6)
    s.arrow([(476, 122), (628, 122)], color=C_ORANGE, both=True)
    s.label(560, 118, 'cmd, A, BA, DQ[31:0]', size=6)
    s.arrow([(306, 179), (628, 179)], color=C_DATA, both=True)
    s.label(560, 175, 'TX / RX', size=6)
    s.arrow([(306, 239), (628, 239)], color=C_DATA, both=True)
    s.label(560, 235, 'SCK, MOSI, MISO, CS', size=6)
    s.arrow([(306, 299), (628, 299)], color=C_DATA, both=True)
    s.arrow([(598, 396), (628, 396)], color=C_DATA)
    s.label(613, 391, 'BCK', size=5.5)
    s.arrow([(628, 470), (600, 470)], color=C_ORANGE)
    s.save(FIG + 'system.svg')


# ---------------------------------------------------------------- board
def board():
    s = SVG(720, 300)
    s.rect(150, 40, 420, 210, '#2f3b2f', '#222', sw=1.2, rx=10)
    s.text(360, 30, 'Tang Nano 20K (top view, not to scale) with the parts NanoMP3 uses', size=7.5, anchor='middle', color='#555', italic=True)
    s.box(300, 95, 120, 92, 'gray', 'GW2AR-18', ['QN88 · 20 736 LUT4', '46 BSRAM · 48 MULT', '64 Mbit SDRAM inside', 'package (2M × 32)'])
    s.box(165, 55, 90, 48, 'cyan', 'USB-C', ['BL616 debugger', 'JTAG + UART'], tsize=8)
    s.box(165, 115, 90, 40, 'gray', '27 MHz', ['crystal, pin 4'], tsize=8)
    s.box(165, 165, 90, 40, 'gray', 'MS5351', ['CLK0/1/2 → 10/11/13'], tsize=8)
    s.box(445, 55, 110, 48, 'yellow', 'TF card slot', ['pins 80–85'], tsize=8)
    s.box(445, 175, 110, 48, 'orange', 'MAX98357A', ['54 DIN, 55 WS, 56 BCK', 'PA_EN 51 · speaker'], tsize=8)
    s.box(445, 115, 110, 48, 'pink', 'Keys, LEDs', ['S1 88, S2 87', 'LED 15–20 (active low)'], tsize=8)
    s.box(300, 200, 120, 36, 'green', 'WS2812', ['pin 79'], tsize=8)
    s.rect(560, 60, 22, 170, '#d0d0d0', '#777', sw=1, rx=2)
    s.text(571, 145, '40-pin RGB LCD FPC', size=6.5, anchor='middle', rot=90, color='#333')
    s.box(600, 70, 110, 150, 'cyan', '4.3" LCD', ['480 × 272', 'RGB565 (5-6-5)', 'DCLK 77, DE 48', 'HS 25, VS 26', 'R 38–42', 'G 32–37', 'B 27–31'], tsize=8.5)
    s.arrow([(582, 145), (600, 145)], color=C_DATA, both=True)
    s.box(10, 100, 120, 80, 'white', 'KY-040 encoder', ['optional, on the header', 'CLK 20, DT 19, SW 18', '(LED 3–5 nets)'], tsize=8)
    s.arrow([(130, 140), (150, 140)], color=C_DATA)
    s.box(10, 40, 120, 44, 'white', 'PC', ['terminal / nanomp3ctl.py'], tsize=8)
    s.arrow([(130, 62), (165, 62)], color=C_DATA, both=True)
    s.box(445, 255, 140, 36, 'white', 'Speaker 4–8 Ω', ['on the 2-pin header'], tsize=8)
    s.arrow([(500, 223), (500, 255)], color=C_ORANGE)
    s.save(FIG + 'board.svg')


# ---------------------------------------------------------------- clocks
def clocks():
    s = SVG(720, 250)
    s.box(10, 30, 100, 44, 'gray', '27 MHz crystal', ['pin 4'])
    s.box(140, 18, 170, 70, 'lav', 'rPLL', ['IDIV_SEL 0, FBDIV_SEL 1', 'ODIV_SEL 16 → VCO 864 MHz', 'CLKOUT 54 MHz', 'CLKOUTP 54 MHz, phase −90°'])
    s.arrow([(110, 52), (140, 52)], color=C_GRAY)
    s.box(360, 10, 160, 40, 'green', 'clk_sys 54 MHz', ['CPU, bus, L3D, display, SD, UART'])
    s.box(360, 58, 160, 34, 'orange', 'sdram_clk 54 MHz (shifted)', [])
    s.arrow([(310, 40), (360, 30)], color=C_GREEN)
    s.arrow([(310, 70), (360, 75)], color=C_ORANGE)
    s.box(560, 10, 150, 40, 'blue', 'pix_ce (÷6) = 9 MHz', ['LCD timing, DCLK toggles'])
    s.arrow([(520, 30), (560, 30)], color=C_GREEN)
    s.box(10, 140, 100, 70, 'gray', 'MS5351', ['set once from the', 'BL616 console', '(pll_clk … -s)'])
    s.box(140, 120, 170, 44, 'orange', 'pin 11 (CLK1)', ['22.5792 MHz = 512 × 44.1 kHz'])
    s.box(140, 172, 170, 44, 'orange', 'pin 13 (CLK2)', ['24.576 MHz = 512 × 48 kHz'])
    s.arrow([(110, 160), (140, 142)], color=C_ORANGE)
    s.arrow([(110, 190), (140, 194)], color=C_ORANGE)
    s.box(360, 130, 160, 76, 'orange', 'glitch-free mux', ['two-flop handshake per input', 'select from AUD.CTRL.FAM', '(synchronised in each domain)'])
    s.arrow([(310, 142), (360, 150)], color=C_ORANGE)
    s.arrow([(310, 194), (360, 186)], color=C_ORANGE)
    s.box(560, 130, 150, 76, 'orange', 'clk_aud', ['PCM FIFO read side', 'I2S: BCK = clk_aud / D', 'D = 8, 12, 16, 24, 32, 48'])
    s.arrow([(520, 168), (560, 168)], color=C_ORANGE)
    s.box(560, 214, 150, 30, 'green', 'SYS.CLKMON', ['edge counts of pins 11, 13 / 1 ms'], tsize=7.5, lsize=6.3)
    s.arrow([(330, 150), (330, 229), (560, 229)], color=C_GREEN, dash='3 2')
    s.text(240, 236, 'no clock on 11/13 → AUD falls back to an NCO on clk_sys (jitter 18.5 ns)', size=6.8, anchor='middle', color=C_RED, italic=True)
    s.save(FIG + 'clocks.svg')


# ---------------------------------------------------------------- address map
def addrmap():
    s = SVG(700, 300)
    rows = [('0x0000_0000', 'RAM', '32 KB BSRAM: code, data, stack', 'yellow'),
            ('0x1000_0000', 'SDRAM', '8 MB: framebuffers, file buffers, heap', 'orange'),
            ('0x2000_0000', 'SYS', 'ID, control, timer, IRQ, clock monitor', 'green'),
            ('0x2100_0000', 'UART', 'BL616 serial link', 'green'),
            ('0x2200_0000', 'SD', 'SPI host + block engine + 512 B buffer', 'green'),
            ('0x2300_0000', 'GPIO', 'keys, encoder, LEDs, WS2812', 'green'),
            ('0x2400_0000', 'DISP', 'timing, layers, palette, text RAM, blitter', 'blue'),
            ('0x2500_0000', 'AUD', 'PCM FIFO status, I2S, volume, clocks', 'orange'),
            ('0x3000_0000', 'L3D', 'registers, reservoir, descriptors, tables', 'pink'),
            ('0x4000_0000 …', '—', 'unmapped: load returns 0xDEAD_BEEF, sets SYS.BUSERR', 'gray')]
    y = 10
    for a, n, d, k in rows:
        f, st, ink = PAL[k]
        s.text(110, y + 17, a, size=8, anchor='end', family=MONO, color='#444')
        s.rect(120, y, 120, 25, f, st, sw=1, rx=2)
        s.text(180, y + 16, n, size=8.5, weight=700, anchor='middle', color=ink)
        s.text(250, y + 16, d, size=7.5, color='#444')
        y += 28
    s.text(500, 30, 'addr[31:28] selects the region,', size=7.5, color='#555')
    s.text(500, 42, 'addr[27:24] the peripheral in 0x2.', size=7.5, color='#555')
    s.text(500, 60, 'Every access: request clock +', size=7.5, color='#555')
    s.text(500, 72, 'acknowledge clock (BSRAM, I/O);', size=7.5, color='#555')
    s.text(500, 84, 'SDRAM 8–14 clocks (Chapter 9).', size=7.5, color='#555')
    s.save(FIG + 'addrmap.svg')


# ---------------------------------------------------------------- BSRAM budget
def bsram():
    items = [('CPU RAM 32 KB', 15, 'yellow'), ('reservoir', 2, 'pink'), ('descriptors', 1, 'pink'),
             ('Huffman ROM', 3, 'pink'), ('pow⁴ᐟ³ ROM', 2, 'pink'), ('spectral ping-pong', 5, 'pink'),
             ('overlap', 3, 'lav'), ('synthesis U', 2, 'lav'), ('coefficients', 1, 'lav'),
             ('PCM FIFO', 2, 'orange'), ('line buffer', 1, 'blue'), ('text RAM', 1, 'blue'), ('font', 2, 'blue'),
             ('SD buffer', 1, 'green'), ('spare', 5, 'white')]
    s = SVG(720, 120)
    x0, w = 10, 700
    bw = w / 46
    x = x0
    for i, (n, c, k) in enumerate(items):
        f, st, ink = PAL[k]
        s.rect(x, 30, c * bw, 34, f, st, sw=0.8, rx=1)
        s.text(x + c * bw / 2, 51, str(c), size=8, weight=700, anchor='middle', color=ink)
        ly = 82 + (i % 3) * 11 if c < 3 else 20
        if c >= 3:
            s.text(x + c * bw / 2, 24, n, size=6.8, anchor='middle', color='#333')
        else:
            s.text(x + c * bw / 2, 76 + (i % 2) * 11, n, size=6.3, anchor='middle', color='#333')
        x += c * bw
    s.text(x0, 112, '46 blocks of 18 Kbit (GW2AR-18): 41 used, 5 spare. Pink: SPE side, lavender: SYN side.', size=7, color='#555', italic=True)
    s.save(FIG + 'bsram.svg')


# ---------------------------------------------------------------- SDRAM map
def sdram_map():
    s = SVG(700, 210)
    regions = [(0x000000, 0x080000, 'FB0', 'framebuffer 0: 512 × 272 × 2 B (stride 1 KB)', 'blue'),
               (0x080000, 0x100000, 'FB1', 'framebuffer 1 (double buffering)', 'blue'),
               (0x100000, 0x180000, 'ASSETS', 'icons, 1-bpp big fonts, wallpaper (from SD)', 'lav'),
               (0x180000, 0x200000, 'FILEBUF', 'file read-ahead ring 512 KB (1 024 sectors)', 'orange'),
               (0x200000, 0x300000, 'DIRCACHE', 'directory + playlist cache (64 B × 16 K entries)', 'green'),
               (0x300000, 0x800000, 'HEAP', 'free for the firmware (sbrk), 5 MB', 'gray')]
    y = 8
    for a, b, n, d, k in regions:
        f, st, ink = PAL[k]
        s.text(150, y + 17, f'0x10{a:06X}', size=8, anchor='end', family=MONO, color='#444')
        s.rect(160, y, 110, 26, f, st, sw=1, rx=2)
        s.text(215, y + 17, n, size=8.5, weight=700, anchor='middle', color=ink)
        s.text(280, y + 17, d, size=7.5, color='#444')
        sz = (b - a) // 1024
        s.text(690, y + 17, f'{sz} KB', size=7.5, anchor='end', color='#666')
        y += 30
    s.text(150, y + 12, '0x1080_0000', size=8, anchor='end', family=MONO, color='#444')
    s.save(FIG + 'sdram_map.svg')


if __name__ == '__main__':
    cover(); system(); board(); clocks(); addrmap(); bsram(); sdram_map()
