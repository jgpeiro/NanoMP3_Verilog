"""Firmware, verification, build and plan figures."""
from figlib import *

FIG = 'fig/'


def fw_struct():
    s = SVG(760, 300)
    s.region(8, 8, 744, 284, 'gray', 'firmware (C, RV32IMC, -Os) · fw/')
    s.box(20, 30, 140, 50, 'pink', 'main.c', ['init, cooperative loop'], lsize=6.5)
    apps = [('player.c', 'state machine, gapless', 'pink'), ('gui/*.c', 'pages, widgets, themes', 'blue'),
            ('shell.c', 'line editor, commands', 'green'), ('playlist.c', 'dir scan, order, shuffle', 'yellow')]
    for i, (n, d, k) in enumerate(apps):
        s.box(190 + i * 140, 30, 130, 50, k, n, [d], lsize=6.5)
    mid = [('mp3/frame.c', 'sync, header, side info', 'pink'), ('mp3/scalefac.c', 'MPEG-1 and LSF scalefactors', 'pink'),
           ('mp3/l3drv.c', 'descriptors, gains, stereo', 'pink'), ('id3.c', 'ID3v1, ID3v2.2–2.4 text', 'yellow'),
           ('ff/ (FatFs R0.15)', 'read-only, LFN, exFAT off', 'yellow')]
    for i, (n, d, k) in enumerate(mid):
        s.box(20 + i * 146, 110, 136, 50, k, n, [d], lsize=6.5)
    hal = [('hal_l3d', 'L3D'), ('hal_aud', 'AUD'), ('hal_sd + diskio', 'SD'), ('hal_disp, gfx', 'DISP'),
           ('hal_uart', 'UART + IRQ'), ('hal_gpio', 'keys, LEDs'), ('hal_sys', 'timer, clocks')]
    for i, (n, d) in enumerate(hal):
        s.box(20 + i * 104, 190, 96, 44, 'green', n, [d], lsize=6.3, tsize=7.5)
    s.box(20, 248, 720, 32, 'gray', 'crt0.S · link.ld · printf.c · mem.c (sbrk in SDRAM) · tables.c (sfb bands, pretab, IS ratios, EQ map)', [], tsize=7.5)
    s.arrow([(380, 80), (380, 110)], C_GRAY); s.arrow([(380, 160), (380, 190)], C_GRAY)
    s.save(FIG + 'fw_struct.svg')


def fw_mem():
    s = SVG(760, 130)
    parts = [('.text + .rodata', 25.5, 'pink', '≈ 25.5 KB'), ('.data/.bss', 2.0, 'yellow', '2 KB'), ('FatFs', 1.2, 'yellow', 'FATFS + FIL + LFN'), ('stack', 3.3, 'gray', '3.3 KB')]
    x = 10
    W = 740 / 32
    for n, kb, k, sub in parts:
        f, st, ink = PAL[k]
        s.rect(x, 20, kb * W, 40, f, st, sw=1, rx=1)
        s.text(x + kb * W / 2, 37, n, size=7.5, weight=700, anchor='middle', color=ink)
        s.text(x + kb * W / 2, 50, sub, size=6.5, anchor='middle', color='#555')
        x += kb * W
    s.text(10, 14, '0x0000_0000', size=7, family=MONO, color='#666')
    s.text(750, 14, '0x0000_8000', size=7, family=MONO, anchor='end', color='#666')
    s.text(10, 80, 'RAM 32 KB (BSRAM, 1 clock wait): reset vector at 0x0, IRQ vector at 0x10. Budget estimate from comparable builds; the link map is checked', size=7, color='#555')
    s.text(10, 92, 'in CI against a 31 KB limit for text+data+bss. Everything large lives in SDRAM: sector cache, file read-ahead, directory cache, heap.', size=7, color='#555')
    s.save(FIG + 'fw_mem.svg')


def player_fsm():
    s = SVG(760, 260)
    st = [('IDLE', 20, 90, 'gray'), ('OPEN', 160, 90, 'yellow'), ('PRIME', 300, 90, 'blue'), ('PLAY', 440, 90, 'green'),
          ('PAUSE', 440, 180, 'lav'), ('DRAIN', 600, 90, 'orange'), ('ERROR', 300, 180, 'pink')]
    for n, x, y, k in st:
        s.box(x, y, 110, 40, k, n, [], tsize=9, rx=14)
    s.arrow([(130, 110), (160, 110)], C_DATA); s.label(145, 104, 'play', size=6.3)
    s.arrow([(270, 110), (300, 110)], C_DATA); s.label(285, 104, 'sync ok', size=6.3)
    s.arrow([(410, 110), (440, 110)], C_DATA); s.label(425, 104, 'FIFO ≥ ½', size=6.3)
    s.arrow([(550, 110), (600, 110)], C_DATA); s.label(575, 104, 'EOF', size=6.3)
    s.arrow([(480, 130), (480, 180)], C_DATA); s.label(468, 160, 'pause', size=6.3, anchor='end')
    s.arrow([(510, 180), (510, 130)], C_DATA); s.label(522, 160, 'pause', size=6.3, anchor='start')
    s.arrow([(655, 90), (655, 60), (215, 60), (215, 90)], C_DATA); s.label(435, 55, 'FIFO low: next file opened while the old tail plays (gapless)', size=6.5)
    s.arrow([(655, 130), (655, 240), (75, 240), (75, 130)], C_GRAY); s.label(560, 236, 'end of list (repeat off) or stop', size=6.3)
    s.arrow([(190, 130), (300, 196)], C_RED); s.label(205, 172, 'no sync in 64 KB', size=6.3, color=C_RED)
    s.arrow([(330, 180), (250, 130)], C_GRAY); s.label(300, 146, 'skip: next file', size=6.3, anchor='start')
    s.text(20, 20, 'player.c: one call per loop iteration, never blocks longer than one frame of work (≈ 0.3 ms)', size=7.5, color='#555', italic=True)
    s.text(20, 32, 'PLAY: keep the reservoir one frame ahead and SPE up to two granules ahead; stop feeding when the PCM FIFO is above ¾', size=7, color='#777')
    s.save(FIG + 'player_fsm.svg')


def feed():
    s = SVG(760, 300)
    steps = [('read 4 B', 'header at the file pointer;\nresync on a bad header', 'white'),
             ('side info', '17 / 32 / 9 B; CRC skip;\nframe length from table', 'white'),
             ('copy main data', 'frame bytes → reservoir\n(32-bit stores, ≈ 105 words)', 'yellow'),
             ('enough data?', 'W − 8·mdb ≥ start of\nreservoir content', 'white'),
             ('per gr, ch', 'BS_POS = part2 start;\nscalefactors via BS_GET', 'white'),
             ('gains', 'q per band, BIN per band;\nwrite descriptor slot', 'white'),
             ('queue', 'HUFF(slot); after ch1:\nSTEREO, ALIAS×2, COMMIT', 'pink')]
    x = 10
    for i, (n, d, k) in enumerate(steps):
        y = 40 if i < 4 else 150
        xx = 10 + (i if i < 4 else i - 4) * 186
        f, st_, ink = PAL[k]
        s.rect(xx, y, 170, 62, f, st_, sw=1.1, rx=3)
        s.text(xx + 85, y + 18, n, size=8.5, weight=700, anchor='middle', color=ink)
        for j, l in enumerate(d.split('\n')):
            s.text(xx + 85, y + 34 + j * 10, l, size=6.8, anchor='middle', color='#444')
    for i in range(3):
        s.arrow([(180 + i * 186, 71), (196 + i * 186, 71)], C_DATA)
    s.arrow([(663, 102), (663, 126), (95, 126), (95, 150)], C_DATA)
    for i in range(2):
        s.arrow([(180 + i * 186, 181), (196 + i * 186, 181)], C_DATA)
    s.arrow([(613, 102), (613, 112)], C_RED, dash='2 2')
    s.label(560, 118, 'no: decode nothing, mute 1 frame', size=6.3, color=C_RED)
    s.text(10, 240, 'Firmware cost per MPEG-1 stereo frame (estimate): header + side info ≈ 1.5 k cycles, copy ≈ 2–5 k, scalefactors and gains ≈ 4 × 1.5 k,', size=7.2, color='#555')
    s.text(10, 252, 'queueing ≈ 0.5 k: 10–13 k cycles per 26 ms frame → 0.5 M cycles/s, under 1 % of the CPU. Intensity stereo adds a wait for HUFF ch1 and ≈ 1 k cycles.', size=7.2, color='#555')
    s.text(10, 270, 'The firmware never touches a spectral sample: everything after the bit reservoir is in L3D.', size=7.2, color=C_RED, weight=500)
    s.save(FIG + 'feed.svg')


def verif():
    s = SVG(760, 250)
    s.box(10, 20, 150, 60, 'yellow', 'test corpus', ['ISO 11172-4 streams', 'LAME CBR/VBR, LSF, 2.5', 'mono, IS, short blocks'], lsize=6.5)
    s.box(200, 10, 170, 50, 'gray', 'float reference', ['minimp3 (CC0) → WAV'], lsize=6.5)
    s.box(200, 70, 170, 60, 'pink', 'fixed-point model', ['tools/l3model.py', 'same formats as RTL', 'dumps every stage'], lsize=6.5)
    s.box(410, 70, 170, 60, 'lav', 'RTL benches', ['Verilator: L3D alone', 'stage vectors in, out', 'bit-exact vs model'], lsize=6.5)
    s.box(410, 150, 170, 60, 'lav', 'SoC bench', ['Verilator: whole SoC', 'SD card model + FAT image', 'I2S → WAV, LCD → PNG'], lsize=6.5)
    s.box(620, 10, 130, 50, 'green', 'accuracy check', ['RMS, max error vs float'], lsize=6.5)
    s.box(620, 90, 130, 50, 'green', 'bit-exact check', ['every stage, every granule'], lsize=6.5)
    s.box(620, 160, 130, 50, 'green', 'board', ['same WAV via I2S tap', 'sha256 of PCM'], lsize=6.5)
    s.arrow([(160, 40), (200, 35)], C_DATA); s.arrow([(160, 60), (200, 100)], C_DATA)
    s.arrow([(370, 35), (620, 35)], C_DATA); s.arrow([(370, 100), (410, 100)], C_DATA)
    s.arrow([(580, 100), (620, 115)], C_DATA); s.arrow([(285, 70), (285, 65), (600, 65), (600, 50), (620, 50)], C_GREEN, dash='3 2')
    s.arrow([(580, 180), (620, 185)], C_DATA)
    s.arrow([(85, 80), (85, 180), (410, 180)], C_DATA)
    s.text(10, 238, 'tools/l3model.py is the contract: the RTL must match it bit for bit, and it must meet the ISO accuracy limits against the float reference.', size=7.2, color='#555', italic=True)
    s.save(FIG + 'verif.svg')


def build():
    s = SVG(760, 150)
    steps = [('gen tables', 'tools/gen_*.py → .hex', 'yellow'), ('firmware', 'riscv gcc -Os → fw.hex', 'pink'),
             ('Yosys', 'synth_gowin', 'lav'), ('nextpnr', 'himbaechel GW2AR-18', 'lav'), ('Apicula', 'gowin_pack → .fs', 'lav'),
             ('openFPGALoader', '-b tangnano20k', 'green')]
    for i, (n, d, k) in enumerate(steps):
        s.box(10 + i * 125, 30, 112, 50, k, n, [d], lsize=6.5)
        if i:
            s.arrow([(10 + i * 125 - 13, 55), (10 + i * 125, 55)], C_DATA)
    s.text(10, 110, 'Fallback: the same RTL and .cst in a Gowin EDA project (gw_sh build.tcl) if a primitive or the in-package SDRAM is not handled by the open flow.', size=7.2, color='#555')
    s.text(10, 124, 'Firmware-only changes: make fw && tools/patch_bram.py swaps the RAM init in the packed bitstream without place and route (open flow).', size=7.2, color='#555')
    s.save(FIG + 'build.svg')


def plan():
    s = SVG(760, 250)
    ms = [('M1', 'SoC skeleton: CPU, RAM, UART shell, GPIO, SDRAM test', 0, 2, 'green'),
          ('M2', 'SD + FatFs: ls / cat over the shell', 2, 1.5, 'green'),
          ('M3', 'Display: timing, FB, text layer, blitter', 2, 2.5, 'blue'),
          ('M4', 'AUD: I2S, FIFO, clock mux, test tones', 3.5, 1.5, 'orange'),
          ('M5', 'l3model.py + table generators', 0, 3, 'yellow'),
          ('M6', 'SPE: reservoir, Huffman, requant, stereo, alias', 3, 3, 'pink'),
          ('M7', 'SYN: IMDCT, synthesis, PCM port', 5, 3, 'lav'),
          ('M8', 'player + GUI pages + visualizer', 6.5, 2.5, 'blue'),
          ('M9', 'compliance, board tests, release', 8.5, 1.5, 'gray')]
    x0, W = 260, 470
    for wk in range(11):
        x = x0 + wk * W / 10
        s.line(x, 20, x, 238, '#e5e5e5', 0.6)
        s.text(x, 15, f'w{wk * 1}', size=6.5, anchor='middle', color='#888')
    for i, (m, d, a, l, k) in enumerate(ms):
        y = 26 + i * 23
        s.text(10, y + 12, m, size=8, weight=700, color=PAL[k][2])
        s.text(34, y + 12, d, size=7.2, color='#333')
        s.rect(x0 + a * W / 10, y + 2, l * W / 10, 15, PAL[k][0], PAL[k][1], sw=0.9, rx=3)
    s.save(FIG + 'plan.svg')


if __name__ == '__main__':
    fw_struct(); fw_mem(); player_fsm(); feed(); verif(); build(); plan()
