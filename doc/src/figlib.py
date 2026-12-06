"""Tiny SVG drawing kit in the OpenCM4F document palette."""
from xml.sax.saxutils import escape

PAL = {
    'pink':   ('#f7dbe2', '#c84063', '#7a1c38'),
    'yellow': ('#f5e7ba', '#c7a443', '#5e4a0e'),
    'green':  ('#d8eedb', '#6fae7a', '#24562e'),
    'lav':    ('#e4dff0', '#8d7fb8', '#382c6b'),
    'blue':   ('#dbe8f6', '#6c9bd2', '#1d4a80'),
    'orange': ('#fde3c8', '#e39b4f', '#7d420c'),
    'gray':   ('#eeeeee', '#9a9a9a', '#333333'),
    'cyan':   ('#d6f0f1', '#4fb3b8', '#165b5e'),
    'white':  ('#ffffff', '#9a9a9a', '#333333'),
}
REGION = {
    'green':  ('#f4faf5', '#6fae7a'),
    'orange': ('#fff7ee', '#e39b4f'),
    'gray':   ('#f7f7f7', '#9a9a9a'),
    'blue':   ('#f3f8fd', '#6c9bd2'),
    'pink':   ('#fdf4f6', '#c84063'),
    'lav':    ('#f7f5fb', '#8d7fb8'),
}
C_DATA = '#2f5d9e'
C_RED = '#c84063'
C_GREEN = '#4f9a5c'
C_ORANGE = '#e08a2e'
C_GRAY = '#777777'
C_TEXT = '#333333'
SANS = "Roboto, 'Roboto', Arial, sans-serif"
COND = "'Roboto Condensed', Roboto, sans-serif"
MONO = "'Roboto Mono', monospace"


class SVG:
    def __init__(self, w, h, bg='#ffffff'):
        self.w, self.h = w, h
        self.items = []
        self.defs = set()
        if bg:
            self.items.append(f'<rect x="0" y="0" width="{w}" height="{h}" fill="{bg}"/>')

    # ---------------------------------------------------------------- basics
    def raw(self, s):
        self.items.append(s)

    def text(self, x, y, s, size=8, weight=400, anchor='start', color=C_TEXT,
             family=SANS, italic=False, rot=None, spacing=None):
        st = ' font-style="italic"' if italic else ''
        tr = f' transform="rotate({rot} {x} {y})"' if rot is not None else ''
        sp = f' letter-spacing="{spacing}"' if spacing else ''
        self.items.append(
            f'<text x="{x:.1f}" y="{y:.1f}" font-family="{family}" font-size="{size}" '
            f'font-weight="{weight}" fill="{color}" text-anchor="{anchor}"{st}{tr}{sp}>{escape(str(s))}</text>')

    def mtext(self, x, y, lines, size=8, lh=None, **kw):
        lh = lh or size * 1.25
        for i, s in enumerate(lines):
            self.text(x, y + i * lh, s, size=size, **kw)

    def rect(self, x, y, w, h, fill='#fff', stroke='#999', sw=1, rx=3, dash=None, opacity=None):
        d = f' stroke-dasharray="{dash}"' if dash else ''
        o = f' fill-opacity="{opacity}"' if opacity is not None else ''
        self.items.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx}" '
                          f'fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{d}{o}/>')

    def line(self, x1, y1, x2, y2, color=C_GRAY, sw=1, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ''
        self.items.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
                          f'stroke="{color}" stroke-width="{sw}"{d}/>')

    def circle(self, x, y, r, fill='#fff', stroke='#999', sw=1):
        self.items.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')

    def path(self, d, fill='none', stroke=C_GRAY, sw=1, dash=None):
        dd = f' stroke-dasharray="{dash}"' if dash else ''
        self.items.append(f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{dd}/>')

    def _marker(self, color):
        mid = 'ah' + color.replace('#', '')
        if mid not in self.defs:
            self.defs.add(mid)
            self.items.insert(0, f'<defs><marker id="{mid}" viewBox="0 0 10 10" refX="9" refY="5" '
                                 f'markerWidth="6" markerHeight="6" orient="auto-start-reverse">'
                                 f'<path d="M0,0 L10,5 L0,10 z" fill="{color}"/></marker></defs>')
        return mid

    def arrow(self, pts, color=C_DATA, sw=1.3, dash=None, head=True, both=False):
        mid = self._marker(color)
        d = 'M' + ' L'.join(f'{x:.1f},{y:.1f}' for x, y in pts)
        dd = f' stroke-dasharray="{dash}"' if dash else ''
        me = f' marker-end="url(#{mid})"' if head else ''
        ms = f' marker-start="url(#{mid})"' if both else ''
        self.items.append(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{sw}"{dd}{me}{ms}/>')

    # ---------------------------------------------------------------- blocks
    def box(self, x, y, w, h, kind='blue', title=None, lines=(), tsize=8.5, lsize=7,
            align='middle', rx=3, sw=1.1, mono_lines=False, title_dy=None):
        fill, stroke, ink = PAL[kind]
        self.rect(x, y, w, h, fill, stroke, sw=sw, rx=rx)
        n = len(lines) + (1 if title else 0)
        total = (tsize + 3 if title else 0) + len(lines) * (lsize * 1.3)
        cy = y + h / 2 - total / 2 + tsize * 0.85
        if title_dy is not None:
            cy = y + title_dy
        cx = x + w / 2 if align == 'middle' else x + 6
        if title:
            self.text(cx, cy, title, size=tsize, weight=700, anchor=align if align == 'middle' else 'start', color=ink)
            cy += tsize * 0.55 + lsize * 1.15
        for s in lines:
            self.text(cx, cy, s, size=lsize, anchor=align if align == 'middle' else 'start', color='#444',
                      family=MONO if mono_lines else SANS)
            cy += lsize * 1.3

    def region(self, x, y, w, h, kind='green', label=None, label_right=False, dash='4 3'):
        fill, stroke = REGION[kind]
        self.rect(x, y, w, h, fill, stroke, sw=1, rx=4, dash=dash)
        if label:
            if label_right:
                self.text(x + w - 6, y + 11, label, size=7.5, weight=500, anchor='end', color=stroke)
            else:
                self.text(x + 6, y + 11, label, size=7.5, weight=500, color=stroke)

    def label(self, x, y, s, size=7, color='#555', anchor='middle', italic=False, weight=400, family=SANS):
        self.text(x, y, s, size=size, anchor=anchor, color=color, italic=italic, weight=weight, family=family)

    def save(self, path):
        body = '\n'.join(self.items)
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
               f'viewBox="0 0 {self.w} {self.h}">\n{body}\n</svg>\n')
        with open(path, 'w') as f:
            f.write(svg)


def regfig(path, fields, width=560, title_bits=32, rows=None):
    """Register layout figure in the OpenCM4F style.
    fields: list of (msb, lsb, name, access, kind) for a 32-bit register.
    Drawn as two 16-bit rows (31..16 on top, 15..0 below)."""
    rows = rows or [(31, 16), (15, 0)]
    rowh, gap, top = 22, 26, 14
    h = top + len(rows) * (rowh + gap) + 4
    s = SVG(width, h)
    x0, x1 = 30, width - 30
    for r, (hi, lo) in enumerate(rows):
        y = top + r * (rowh + gap)
        nb = hi - lo + 1
        bw = (x1 - x0) / nb

        def bx(bit):
            return x0 + (hi - bit) * bw
        s.rect(x0, y, x1 - x0, rowh, '#fff', '#555', sw=1, rx=0)
        labelled = set()
        for (msb, lsb, name, acc, kind) in fields:
            a, b = min(msb, hi), max(lsb, lo)
            if a < b:
                continue
            xa, xb = bx(a), bx(b) + bw
            fill = PAL[kind][0] if kind else '#ffffff'
            s.rect(xa, y, xb - xa, rowh, fill, '#555', sw=0.8, rx=0)
            s.text((xa + xb) / 2, y + rowh / 2 + 3, name, size=7 if (xb - xa) > 30 else 6,
                   anchor='middle', color='#222')
            if acc:
                s.text((xa + xb) / 2, y + rowh + 9, acc, size=6, anchor='middle', color='#666')
            for bit in (a, b):
                if bit not in labelled:
                    labelled.add(bit)
                    xx = bx(bit) + bw / 2 if bit == a else bx(bit) + bw / 2
                    s.text(bx(bit) + (2 if bit == a else bw - 2), y - 3, str(bit), size=6.5,
                           anchor='start' if bit == a else 'end', color='#555')
        # unlabeled reserved fill
    s.save(path)
