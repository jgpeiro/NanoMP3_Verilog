"""LCD mock-ups of the NanoMP3 user interface, drawn at the panel's native 480 x 272 pixels.
Text is placed on the 8 x 16 cell grid of the text layer (Roboto Mono 13.33 px has an 8 px advance)."""
import math, random
from figlib import SVG, MONO, SANS

FIG = 'fig/'
BG0, BG1 = '#0a0e1d', '#1b2142'
INK, DIM, MUTE = '#e9ecff', '#8f98c8', '#566092'
PINK, CYAN, GOLD, GREEN = '#ff4f8b', '#2fd6e8', '#ffc857', '#5be38a'
PANEL = '#ffffff'


class LCD(SVG):
    def __init__(self):
        super().__init__(480, 272, bg=None)
        self.raw('<defs><linearGradient id="bg" x1="0" y1="0" x2="0.35" y2="1"><stop offset="0" stop-color="%s"/>'
                 '<stop offset="1" stop-color="%s"/></linearGradient>'
                 '<linearGradient id="bar" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="%s"/>'
                 '<stop offset="0.6" stop-color="#9b7bff"/><stop offset="1" stop-color="%s"/></linearGradient>'
                 '<linearGradient id="art" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#ff4f8b"/>'
                 '<stop offset="0.55" stop-color="#7b4bff"/><stop offset="1" stop-color="#1fb6d6"/></linearGradient>'
                 '<linearGradient id="prog" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="%s"/>'
                 '<stop offset="1" stop-color="%s"/></linearGradient></defs>' % (BG0, BG1, CYAN, PINK, CYAN, PINK))
        self.raw('<rect x="0" y="0" width="480" height="272" fill="url(#bg)"/>')

    def t(self, col, row, s, fg=INK, bold=False, dx=0, dy=0):
        self.text(col * 8 + dx, row * 16 + 12 + dy, s, size=13.33, family=MONO, color=fg, weight=700 if bold else 400)

    def cells(self, col, row, n, bg, opacity=1.0, rows=1):
        self.rect(col * 8, row * 16, n * 8, 16 * rows, bg, 'none', sw=0, rx=0, opacity=opacity)

    def status(self, title):
        self.cells(0, 0, 60, '#070a16')
        self.note(4, 3, 9, PINK)
        self.t(2, 0, 'NanoMP3', INK, bold=True)
        self.t(11, 0, title, DIM)
        self.sd(378, 3)
        self.speaker(394, 3)
        self.t(51, 0, '18', INK)
        self.t(54, 0, '21:47', DIM)
        self.line(0, 16, 480, 16, '#2a3160', 1)

    def keys(self, items):
        self.cells(0, 16, 60, '#070a16')
        self.line(0, 256, 480, 256, '#2a3160', 1)
        col = 1
        for k, lab in items:
            self.rect(col * 8 - 2, 258, len(k) * 8 + 4, 12, '#2a3160', 'none', sw=0, rx=2)
            self.t(col, 16, k, CYAN, dy=-1)
            self.t(col + len(k) + 1, 16, lab, DIM, dy=-1)
            col += len(k) + len(lab) + 3

    # small icons drawn as the custom glyphs 0x01-0x1F of the font ROM
    def note(self, x, y, h, c):
        self.circle(x + 2.5, y + h - 2, 2.4, c, c, 0.5)
        self.line(x + 4.6, y + h - 2, x + 4.6, y, c, 1.3)
        self.line(x + 4.6, y, x + 8, y + 2.5, c, 1.3)

    def folder(self, x, y, c):
        self.path(f'M{x},{y + 3} L{x + 3},{y + 3} L{x + 4.5},{y + 1} L{x + 9},{y + 1} L{x + 9},{y + 9} L{x},{y + 9} Z', fill=c, stroke='none')

    def sd(self, x, y):
        self.path(f'M{x},{y + 1} L{x + 5},{y + 1} L{x + 8},{y + 4} L{x + 8},{y + 11} L{x},{y + 11} Z', fill='none', stroke=GREEN, sw=1.2)

    def speaker(self, x, y):
        self.path(f'M{x},{y + 4} L{x + 3},{y + 4} L{x + 7},{y} L{x + 7},{y + 11} L{x + 3},{y + 7} L{x},{y + 7} Z', fill=INK, stroke='none')

    def play(self, x, y, c, s=8):
        self.path(f'M{x},{y} L{x + s},{y + s / 2} L{x},{y + s} Z', fill=c, stroke='none')

    def bars(self, x0, y0, w, h, n=32, seed=5, peaks=True):
        random.seed(seed)
        bw = w / n
        for i in range(n):
            lvl = 0.3 + 0.55 * math.exp(-((i - 5) / 6.5) ** 2) + 0.3 * math.exp(-((i - 19) / 4) ** 2) + random.uniform(-0.08, 0.1)
            lvl = max(0.06, min(0.97, lvl * (1 - i / 90)))
            bh = lvl * h
            x = x0 + i * bw
            self.raw(f'<rect x="{x + 1:.1f}" y="{y0 + h - bh:.1f}" width="{bw - 3:.1f}" height="{bh:.1f}" fill="url(#bar)"/>')
            for k in range(int(bh // 4)):
                self.rect(x + 1, y0 + h - (k + 1) * 4, bw - 3, 1, BG0, 'none', sw=0, rx=0, opacity=0.55)
            if peaks:
                pk = min(h, bh + 4 + random.uniform(0, 9))
                self.rect(x + 1, y0 + h - pk - 2, bw - 3, 2, INK, 'none', sw=0, rx=0)


def big_digits(s, x, y, txt, c=INK, size=30):
    s.text(x, y, txt, size=size, family="'Roboto Mono'", weight=500, color=c)


def now_playing():
    s = LCD()
    s.status('/MUSIC/Night Drive')
    # cover art panel (blitter GRAD + disc)
    s.raw('<rect x="12" y="26" width="112" height="112" rx="6" fill="url(#art)"/>')
    for r, c, o in ((44, '#0a0e1d', 0.55), (36, '#0a0e1d', 0.35), (14, '#ffffff', 0.9), (3, '#0a0e1d', 1)):
        s.raw(f'<circle cx="68" cy="82" r="{r}" fill="{c}" fill-opacity="{o}"/>')
    s.raw('<circle cx="68" cy="82" r="28" fill="none" stroke="#ffffff" stroke-opacity="0.18"/>')
    s.raw('<circle cx="68" cy="82" r="22" fill="none" stroke="#ffffff" stroke-opacity="0.12"/>')
    # title block (text layer)
    s.t(17, 2, 'Neon Boulevard', INK, bold=True)
    s.t(17, 3, 'The Midnight Engines', CYAN)
    s.t(17, 4, 'City Lights · 2024 · 03/12', DIM)
    # format chips
    x = 136
    for lab, c in (('MPEG-1 L3', PINK), ('320 kbps', CYAN), ('44.1 kHz', GOLD), ('JOINT M/S', GREEN)):
        w = len(lab) * 6.2 + 10
        s.rect(x, 86, w, 14, 'none', c, sw=1, rx=7)
        s.text(x + w / 2, 96, lab, size=8.5, family=SANS, weight=700, anchor='middle', color=c)
        x += w + 6
    big_digits(s, 136, 136, '01:23', INK)
    s.text(232, 136, '/ 04:56', size=14, family=MONO, color=DIM)
    s.play(330, 116, PINK, 14)
    s.text(350, 128, 'PLAYING', size=9, family=SANS, weight=700, color=PINK)
    s.text(350, 139, 'repeat all · eq rock', size=8, family=SANS, color=MUTE)
    # progress bar
    s.rect(12, 148, 456, 5, '#2a3160', 'none', sw=0, rx=2.5)
    s.raw('<rect x="12" y="148" width="128" height="5" rx="2.5" fill="url(#prog)"/>')
    s.circle(140, 150.5, 5, INK, PINK, 1.5)
    # spectrum
    s.rect(12, 160, 456, 92, '#ffffff', 'none', sw=0, rx=4, opacity=0.035)
    s.bars(18, 166, 444, 82)
    s.keys([('S1', 'play/pause'), ('S2', 'next'), ('hold S2', 'browse'), ('enc', 'volume')])
    s.save(FIG + 'gui_now.svg')


def browser():
    s = LCD()
    s.status('Browse')
    s.cells(0, 1, 60, '#ffffff', 0.04)
    s.folder(10, 20, GOLD)
    s.t(3, 1, '/MUSIC/Night Drive', INK, bold=True)
    s.t(46, 1, '12 files', DIM)
    items = [('..', 'dir', ''), ('Bonus Tracks', 'dir', ''), ('01 Overture.mp3', 'mp3', '3:41'),
             ('02 Night Drive.mp3', 'mp3', '4:12'), ('03 Neon Boulevard.mp3', 'mp3', '4:56'),
             ('04 Chrome Hearts.mp3', 'mp3', '5:03'), ('05 Static Rain.mp3', 'mp3', '3:58'),
             ('06 Afterglow (Extended).mp3', 'mp3', '7:21'), ('07 Tunnel Lights.mp3', 'mp3', '4:34'),
             ('08 Signal Lost.mp3', 'mp3', '3:27'), ('09 Arcade Heart.mp3', 'mp3', '4:05'),
             ('10 Morning Static.mp3', 'mp3', '6:12'), ('cover.bmp', 'oth', '')]
    for i, (n, k, d) in enumerate(items):
        row = 2 + i
        sel = (n.startswith('03'))
        if sel:
            s.cells(1, row, 56, PINK, 0.32)
            s.rect(8, row * 16, 2, 16, PINK, 'none', sw=0, rx=0)
        if k == 'dir':
            s.folder(20, row * 16 + 3, GOLD)
            s.t(4, row, n, GOLD)
        elif k == 'mp3':
            s.note(20, row * 16 + 3, 10, PINK if sel else CYAN)
            s.t(4, row, n, INK if sel else '#cfd5f5', bold=sel)
            s.t(52, row, d.rjust(4), INK if sel else DIM)
        else:
            s.t(4, row, n, MUTE)
        if n.startswith('03'):
            s.play(392, row * 16 + 4, PINK, 8)
    s.rect(470, 34, 3, 216, '#2a3160', 'none', sw=0, rx=1.5)
    s.rect(470, 60, 3, 90, CYAN, 'none', sw=0, rx=1.5)
    s.keys([('S1', 'down'), ('S2', 'open/play'), ('hold S2', 'back'), ('enc', 'scroll')])
    s.save(FIG + 'gui_browse.svg')


def settings():
    s = LCD()
    s.status('Settings · Equalizer')
    s.t(2, 1, 'EQUALIZER', CYAN, bold=True)
    s.t(13, 1, 'preset: ROCK', DIM)
    bands = ['31', '63', '125', '250', '500', '1k', '2k', '4k', '8k', '16k']
    gains = [6, 4.5, 1.5, -1.5, -3, -1.5, 1.5, 4.5, 6, 7.5]
    x0, y0, H = 24, 44, 120
    s.line(18, y0 + H / 2, 300, y0 + H / 2, '#2a3160', 1)
    for i, (b, g) in enumerate(zip(bands, gains)):
        x = x0 + i * 28
        s.rect(x + 7, y0, 4, H, '#2a3160', 'none', sw=0, rx=2)
        yy = y0 + H / 2 - g / 12 * (H / 2)
        top, bot = min(yy, y0 + H / 2), max(yy, y0 + H / 2)
        s.raw(f'<rect x="{x + 7}" y="{top:.1f}" width="4" height="{bot - top:.1f}" rx="2" fill="url(#bar)"/>')
        sel = (i == 7)
        s.rect(x + 1, yy - 4, 16, 8, PINK if sel else INK, 'none', sw=0, rx=2)
        s.text(x + 9, y0 + H + 14, b, size=9, family=SANS, anchor='middle', color=INK if sel else DIM, weight=700 if sel else 400)
        if sel:
            s.text(x + 9, yy - 8, f'+{g:g} dB', size=8.5, family=SANS, anchor='middle', color=PINK, weight=700)
    s.text(24, 200, '1.5 dB steps · applied to the scalefactor exponents (no extra multiply)', size=8, family=SANS, color=MUTE)
    # options list
    s.rect(316, 30, 156, 220, '#ffffff', 'none', sw=0, rx=5, opacity=0.045)
    opts = [('Volume', '18 / 31'), ('Repeat', 'all'), ('Shuffle', 'off'), ('Visualizer', 'bars'), ('Theme', 'neon'),
            ('Gapless', 'on'), ('Backlight', '80 %'), ('Baud', '115200'), ('Audio clk', 'MS5351'), ('About', '')]
    for i, (k, v) in enumerate(opts):
        row = 2 + i * 1.25
        y = 34 + i * 21
        if i == 3:
            s.rect(320, y - 2, 148, 18, PINK, 'none', sw=0, rx=3, opacity=0.3)
        s.text(328, y + 11, k, size=10, family=SANS, color=INK if i == 3 else '#cfd5f5', weight=700 if i == 3 else 400)
        s.text(462, y + 11, v, size=10, family=SANS, anchor='end', color=CYAN if i == 3 else DIM)
    s.keys([('S1', 'select'), ('S2', 'change'), ('enc', 'adjust'), ('hold S2', 'back')])
    s.save(FIG + 'gui_settings.svg')


def info():
    s = LCD()
    s.status('System')
    s.t(2, 1, 'DECODER', CYAN, bold=True)
    rows = [('frames', '18 342'), ('errors / resync', '0 / 1'), ('L3D load', '12.4 %'), ('SPE / SYN busy', '1.6 / 10.8 %'),
            ('CPU load', '9.7 %'), ('PCM FIFO', ''), ('underruns', '0'), ('reservoir', '1 912 B')]
    for i, (k, v) in enumerate(rows):
        s.t(2, 2 + i, k, DIM)
        s.t(18, 2 + i, v, INK)
    s.rect(144, 7 * 16 + 4, 80, 8, '#2a3160', 'none', sw=0, rx=2)
    s.raw('<rect x="144" y="116" width="58" height="8" rx="2" fill="url(#prog)"/>')
    s.t(29, 7, '73 %', INK)
    s.t(2, 11, 'STORAGE', CYAN, bold=True)
    for i, (k, v) in enumerate([('card', 'SDHC 32 GB, FAT32'), ('read', '1.42 MB/s'), ('cluster', '32 KB')]):
        s.t(2, 12 + i, k, DIM)
        s.t(11, 12 + i, v, INK)
    # right column
    s.t(34, 1, 'CLOCKS', CYAN, bold=True)
    for i, (k, v, c) in enumerate([('sys', '54.000 MHz', INK), ('pin 11', '22.579 MHz', GREEN), ('pin 13', '24.576 MHz', GREEN), ('audio', 'FAM 0, D = 8', INK)]):
        s.t(34, 2 + i, k, DIM)
        s.t(42, 2 + i, v, c)
    s.t(34, 7, 'LEVELS', CYAN, bold=True)
    for i, (ch, lv) in enumerate((('L', 0.72), ('R', 0.66))):
        y = 8 * 16 + 4 + i * 18
        s.t(34, 8 + i * 1.125, ch, DIM)
        s.rect(290, y, 170, 10, '#2a3160', 'none', sw=0, rx=2)
        n = int(lv * 34)
        for k in range(n):
            c = GREEN if k < 22 else (GOLD if k < 29 else PINK)
            s.rect(290 + k * 5, y + 1, 4, 8, c, 'none', sw=0, rx=0.5)
    s.t(34, 11, 'UPTIME', CYAN, bold=True)
    s.t(34, 12, '00:42:17', INK)
    s.t(34, 13, 'build 2026-12-06', DIM)
    s.keys([('S1', 'page'), ('S2', 'reset stats'), ('hold S2', 'back')])
    s.save(FIG + 'gui_info.svg')


def palette():
    cols = [('0', 'transparent', None), ('1', 'ink', INK), ('2', 'dim', DIM), ('3', 'mute', MUTE), ('4', 'pink', PINK), ('5', 'cyan', CYAN),
            ('6', 'gold', GOLD), ('7', 'green', GREEN), ('8', 'bar bg', '#070a16'), ('9', 'line', '#2a3160'), ('10', 'select', PINK),
            ('11', 'list ink', '#cfd5f5'), ('12', 'red', '#ff5a5a'), ('13', 'violet', '#9b7bff'), ('14', 'white', '#ffffff'), ('15', 'black', '#000000')]
    s = SVG(760, 70)
    for i, (n, lab, c) in enumerate(cols):
        x = 10 + i * 46.5
        if c:
            s.rect(x, 8, 40, 26, c, '#999', sw=0.6, rx=2)
        else:
            s.rect(x, 8, 40, 26, '#ffffff', '#999', sw=0.6, rx=2, dash='3 2')
        s.text(x + 20, 46, n, size=7.5, weight=700, anchor='middle', color='#333')
        s.text(x + 20, 57, lab, size=6.5, anchor='middle', color='#666')
    s.save(FIG + 'palette.svg')


def pages():
    from figlib import PAL, C_DATA
    s = SVG(760, 180)
    boxes = [('Now Playing', 'pink', 20), ('Browse', 'blue', 210), ('Settings / EQ', 'lav', 400), ('System', 'green', 590)]
    for n, k, x in boxes:
        s.box(x, 50, 150, 60, k, n, [])
    from figlib import SVG as _S
    s.arrow([(170, 70), (210, 70)], C_DATA); s.label(190, 64, 'hold S2', size=6.5)
    s.arrow([(210, 92), (170, 92)], C_DATA); s.label(190, 104, 'S2 on a file', size=6.5)
    s.arrow([(95, 50), (95, 26), (475, 26), (475, 50)], C_DATA); s.label(285, 21, 'hold S1 (menu): S1 cycles pages', size=6.5)
    s.arrow([(475, 110), (475, 136), (95, 136), (95, 110)], C_DATA); s.label(285, 148, 'hold S2 = back to Now Playing', size=6.5)
    s.arrow([(550, 80), (590, 80)], C_DATA)
    s.label(570, 74, 'S1 page', size=6.5)
    s.text(380, 172, 'Every page can also be reached from the shell (page now | browse | eq | sys); the encoder adjusts the focused control.', size=7, anchor='middle', color='#666', italic=True)
    s.save(FIG + 'pages.svg')


if __name__ == '__main__':
    now_playing(); browser(); settings(); info(); palette(); pages()
