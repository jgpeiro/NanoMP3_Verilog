"""WaveDrom sources of the timing diagrams (fig/w_*.svg). The diagrams follow the RTL rules of this
document; cycle counts are the ones stated in the text. The output is re-skinned in the document palette."""
import json, subprocess, os, re

os.makedirs('wave', exist_ok=True)

SKIN = {
    '#ffffb4': '#f5e7ba',   # 3 yellow
    '#ffe0b9': '#fde3c8',   # 4 orange
    '#b9e0ff': '#dbe8f6',   # 5 blue
    '#ccfdfe': '#d6f0f1',   # 6 cyan
    '#cdfdc5': '#d8eedb',   # 7 green
    '#f0c1fb': '#e4dff0',   # 8 lavender
    '#f5c2c0': '#f7dbe2',   # 9 pink
    '#0041c4': '#c84063',   # arrows / edge labels
}


def emit(name, obj):
    src = f'wave/{name}.json'
    with open(src, 'w') as f:
        json.dump(obj, f, indent=1)
    out = f'fig/w_{name}.svg'
    subprocess.run(['npx', 'wavedrom-cli', '-i', src, '-s', out], check=True)
    svg = open(out).read()
    svg = svg.replace('font-family:Helvetica', "font-family:'Roboto Condensed'")
    svg = svg.replace('font-size:11pt', 'font-size:8.5pt')
    for a, b in SKIN.items():
        svg = svg.replace(a, b)
    svg = svg.replace('stroke:#000;stroke-width:1;', 'stroke:#3a3a3a;stroke-width:1;')
    svg = svg.replace('stroke:#000;stroke-width:0.5', 'stroke:#c8c8c8;stroke-width:0.5')
    m = re.search(r'<svg[^>]*width="(\d+)"[^>]*viewBox="0 0 (\d+) (\d+)"', svg)
    w, h = m.group(2), m.group(3)
    # light panel behind the diagram, as in the earlier documents
    svg = svg.replace('</style>', f'</style><rect x="0" y="0" width="{w}" height="{h}" rx="3" fill="#f6f6f6"/>', 1)
    open(out, 'w').write(svg)


def rep(c, n):
    return c + '.' * (n - 1)


# ------------------------------------------------------------ resets
def reset():
    emit('reset', {'signal': [
        {'name': 'clk_27', 'wave': 'p.........|.......'},
        {'name': 'pll_lock', 'wave': '0..1......|.......'},
        {'name': 'por_cnt', 'wave': '=..=======|=.x....', 'data': ['0', '0', '1', '2', '3', '4', '5', '6', '…', '2^15']},
        {'name': 'rst_sys (sync)', 'wave': '1.........|..0....'},
        {'name': 'sdram_init', 'wave': '0.........|..1..0.', 'node': '.............a...b'},
        {'name': 'cpu resetn', 'wave': '0.........|.....1.', 'node': '................c'},
    ], 'edge': ['a<->b 200 µs + PALL, 8×REF, MRS', 'b~>c release'], 'config': {'hscale': 1},
        'head': {'text': 'power-up: 2^15 clocks after PLL lock, then the SDRAM initialisation; the CPU starts when SDRAM is ready'}})


def bus():
    emit('bus', {'signal': [
        {'name': 'clk_sys', 'wave': 'p..............'},
        {'name': 'mem_valid', 'wave': '01.01.0.1.....0'},
        {'name': 'mem_addr', 'wave': 'x3.x4.x.5.....x', 'data': ['RAM 0x0124', 'AUD.LEVEL', 'SDRAM 0x1018_0400']},
        {'name': 'mem_ready', 'wave': '0.10.10.......10'[:15]},
        {'name': 'mem_rdata', 'wave': 'x.3x.4x.......5', 'data': ['insn', 'level', 'word']},
        {'name': 'sdram port', 'wave': 'x.......7.....x', 'data': ['wait arbiter · ACT · tRCD · RD · CL 2 · PRE']},
    ], 'config': {'hscale': 1},
        'head': {'text': 'PicoRV32 native interface: RAM and I/O answer in the second clock, SDRAM after 6–14 clocks'}})


# ------------------------------------------------------------ L3D
def getbits():
    emit('getbits', {'signal': [
        {'name': 'clk_sys', 'wave': 'p.........'},
        {'name': 'mem_valid', 'wave': '01.01.0...'},
        {'name': 'mem_addr', 'wave': 'x3.x4.x...', 'data': ['BS_GET+4·4', 'BS_GET+4·3']},
        {'name': 'mem_ready', 'wave': '0.10.10...'},
        {'name': 'mem_rdata', 'wave': 'x.3x.4x...', 'data': ['0xB', '5']},
        {'name': 'BS_POS', 'wave': '=..=..=...', 'data': ['1 872', '1 876', '1 879']},
        {'name': 'window A', 'wave': '5..5..5...', 'data': ['1011 0101 1…', '0101 1…', '1…']},
    ], 'config': {'hscale': 1.2},
        'head': {'text': 'bit reader A: a load from BS_GET + 4·n returns n bits and advances BS_POS'}})


def huff():
    emit('huff', {'signal': [
        {'name': 'clk_sys', 'wave': 'p............'},
        {'name': 'state', 'wave': '3.4.4..5.3.4.', 'data': ['WALK', 'LIN x', 'LIN y', 'C1', 'WALK', 'LIN']},
        {'name': 'rom_addr', 'wave': '=.==.........', 'data': ['root+0x2', 'p+3', '-']},
        {'name': 'leaf', 'wave': '0.10.....10..'},
        {'name': 'consume', 'wave': '=.===..=.==.=', 'data': ['4', '2+0', '13', '13', '1', '5', '3', '9']},
        {'name': 'out_valid', 'wave': '0..1..1.0..1.'},
        {'name': '(line, is)', 'wave': 'x..3..4.x..5.', 'data': ['(210, 15+4 811)', '(211, −15−7 120)', '(212, 3)']},
        {'name': 'region', 'wave': '6............', 'data': ['region 1: table 24, linbits 13']},
    ], 'config': {'hscale': 1.1},
        'head': {'text': 'two big values with linbits (table 24): one leaf, then linbits + sign for x and for y'}})


def requant():
    emit('requant', {'signal': [
        {'name': 'clk_sys', 'wave': 'p..........'},
        {'name': 'in_valid', 'wave': '01......0..'},
        {'name': 'line', 'wave': 'x3333333x..', 'data': ['35', '36', '37', '38', '39', '40', '41']},
        {'name': 'band b', 'wave': 'x4.5.....x.', 'data': ['b 6 (end 36)', 'b 7, q = −51']},
        {'name': 'pow43 rd', 'wave': 'x.=======x.', 'data': ['', '', '', '', '', '', '']},
        {'name': 'MAC', 'wave': 'x..8888888x', 'data': ['', '', '', '', '', '', '']},
        {'name': 'xr_we', 'wave': '0...1......'},
        {'name': 'xr (s3.20)', 'wave': 'x...9999999', 'data': ['35', '36', '37', '38', '39', '40', '41']},
    ], 'config': {'hscale': 1},
        'head': {'text': 'requantizer: one line per clock, three-stage pipeline (ROM read, multiply, shift/round/write)'}})


def l3sched():
    emit('l3sched', {'signal': [
        {'name': 'time (k clocks)', 'wave': '=.=.=.=.=.=.=.=.=.=.', 'data': ['0', '2', '4', '6', '8', '10', '12', '14', '16', '18']},
        ['firmware',
         {'name': 'CPU', 'wave': '3...x......3...x....', 'data': ['frame n (12 cmds)', 'frame n+1']},
         ],
        ['SPE',
         {'name': 'op', 'wave': 'x.997884x..997884x..', 'data': ['H0', 'H1', 'MS', 'A0', 'A1', 'C', 'H0', 'H1', 'MS', 'A0', 'A1', 'C']},
         {'name': 'FULL[A]', 'wave': '0.......1...........', 'node': '........c'},
         {'name': 'FULL[B]', 'wave': '0.................1.'},
         ],
        ['SYN',
         {'name': 'op', 'wave': 'x.......8....5......', 'data': ['IMDCT L, R', 'polyphase … (≈ 55 k)'], 'node': '........d'},
         {'name': 'PCM FIFO', 'wave': '=.........=.........', 'data': ['level 860 / 1024', 'SYN waits for 32 free']},
         ],
    ], 'edge': ['c~>d COMMIT starts SYN'], 'config': {'hscale': 0.9},
        'head': {'text': 'one MPEG-1 stereo frame (not to scale in the SYN row): SPE finishes a granule in ≈ 9 k clocks, SYN needs ≈ 80 k'}})


def synslot():
    emit('synslot', {'signal': [
        {'name': 'phase', 'wave': '3....4...3....4...', 'data': ['matrix L (1 024)', 'window L (512)', 'matrix R (1 024)', 'window R (512)']},
        {'name': 'C[m] write', 'wave': '0.1.0....0.1.0....'},
        {'name': 'pcm_l valid', 'wave': '0....1..0.........'},
        {'name': 'staging[j]', 'wave': 'x....5...........x', 'data': ['L[0..31] held']},
        {'name': 'pcm push (L, R)', 'wave': '0.............1..0'},
    ], 'config': {'hscale': 1.1},
        'head': {'text': 'one time slot, not to scale: 2 × (1 024 + 512) MAC; left samples wait in a 32-entry staging RAM, the right channel pushes pairs'}})


def imdct():
    emit('imdct', {'signal': [
        {'name': 'step', 'wave': '3..4.....5...6..', 'data': ['load X[0..17]', 'z = Σ cos·X: 18 × 18 MAC', 'window, + overlap', 'write']},
        {'name': 'mac_clr', 'wave': '0..10.10.0......'},
        {'name': 'cos rd', 'wave': 'x..======x......', 'data': ['c[0][0]', 'c[0][1]', '…', 'c[1][0]', '…', 'c[17][17]']},
        {'name': 'z valid', 'wave': '0.....1..10.....'},
        {'name': 'spec/ov we', 'wave': '0............1.0'},
    ], 'config': {'hscale': 1.2},
        'head': {'text': 'one long-block subband, not to scale: 18 loads, 324 MAC, 36 window products, 18 + 18 writes ≈ 370 clocks'}})


# ------------------------------------------------------------ audio
def pcmcdc():
    emit('pcmcdc', {'signal': [
        ['clk_sys',
         {'name': 'clk_sys', 'wave': 'p..........', 'period': 1},
         {'name': 'push', 'wave': '01.0.......'},
         {'name': 'wptr_gray', 'wave': '=.==.......', 'data': ['0x2A', '0x3E', '0x3F'], 'node': '...a'},
         {'name': 'rptr_gray (2 flops)', 'wave': '=.....=....', 'data': ['0x11', '0x13'], 'node': '......d'},
         ],
        ['clk_aud',
         {'name': 'clk_aud', 'wave': 'p......', 'period': 1.57},
         {'name': 'wptr_s2', 'wave': '=..=...', 'period': 1.57, 'data': ['0x2A', '0x3F'], 'node': '...b'},
         {'name': 'pop (LRCK edge)', 'wave': '0.10...', 'period': 1.57, 'node': '..c'},
         ],
    ], 'edge': ['a~>b 2 flops', 'c~>d 2 flops'], 'config': {'hscale': 1.3},
        'head': {'text': 'PCM FIFO crossing: Gray pointers, two flops each way; FULL is pessimistic, EMPTY is pessimistic'}})


def i2s():
    emit('i2s', {'signal': [
        {'name': 'BCK', 'wave': 'n.....|...n.....|...'},
        {'name': 'WS (LRCK)', 'wave': '0.....|...1.....|...'},
        {'name': 'DIN, I2S', 'wave': 'x45...|.6xx45...|.6x', 'data': ['L15', 'L14 …', 'L0', 'R15', 'R14 …', 'R0']},
        {'name': 'DIN, left-just.', 'wave': '45....|6x.45....|6x.', 'data': ['L15', 'L14 …', 'L0', 'R15', 'R14 …', 'R0']},
        {'name': 'DIN, right-just.', 'wave': 'x.....|456x.....|456', 'data': ['L15', '…', 'L0', 'R15', '…', 'R0']},
    ], 'config': {'hscale': 1.1},
        'head': {'text': '64 BCK per frame, 16-bit data in 32-bit slots, MSB first; DIN changes on the falling BCK edge, the amplifier samples on the rising edge'}})


def audstart():
    emit('audstart', {'signal': [
        {'name': 'AUD.CTRL.RUN', 'wave': '01..........'},
        {'name': 'PA_EN (pin 51)', 'wave': '0.1.........', 'node': '..a'},
        {'name': 'BCK, WS', 'wave': '0.=.........', 'data': ['running, zeros']},
        {'name': 'MUTE', 'wave': '1.....0.....', 'node': '......b'},
        {'name': 'gain', 'wave': '=.....=.....', 'data': ['0', 'ramp to VOL over 2 ms']},
        {'name': 'DIN', 'wave': '0.....=.....', 'data': ['music']},
    ], 'edge': ['a~>b ≥ 10 ms (amp wake-up)'], 'config': {'hscale': 1.1},
        'head': {'text': 'start-up without a click: clocks and zeros first, then un-mute with a gain ramp'}})


# ------------------------------------------------------------ SDRAM
def sdram_rd():
    emit('sdram_rd', {'signal': [
        {'name': 'clk_sys', 'wave': 'p...........|....'},
        {'name': 'cmd', 'wave': '=3=4444=====|=5=.', 'data': ['NOP', 'ACT', 'NOP', 'RD c0', 'RD c1', 'RD c2', 'RD c3', '…', '…', '…', '…', '…', 'RD c239', 'PRE', 'NOP']},
        {'name': 'BA, A', 'wave': 'x3x4444xxxxx|4=x.', 'data': ['b, row', '0', '1', '2', '3', '239', 'b']},
        {'name': 'DQ', 'wave': 'z.....6666666|66z', 'data': ['d0', 'd1', 'd2', 'd3', 'd4', 'd5', 'd6', 'd238', 'd239']},
        {'name': 'lb_we', 'wave': '0......1.....|.10'},
    ], 'config': {'hscale': 1},
        'head': {'text': 'display line fetch: ACT, tRCD = 2, 240 back-to-back reads, data 2 clocks later, PRE; ≈ 246 clocks of 3 150'}})


def sdram_wr():
    emit('sdram_wr', {'signal': [
        {'name': 'clk_sys', 'wave': 'p..........'},
        {'name': 'cmd', 'wave': '3=5=.6=4=..', 'data': ['ACT', 'NOP', 'WR', 'NOP', 'PRE', 'NOP', 'REF', 'NOP']},
        {'name': 'DQ', 'wave': 'z.5z.......', 'data': ['data']},
        {'name': 'DQM', 'wave': '=.5=.......', 'data': ['F', '0010', 'F']},
        {'name': 'cpu ready', 'wave': '0.10.......'},
    ], 'config': {'hscale': 1},
        'head': {'text': 'CPU byte write (DQM) acknowledged at WR; tWR 2 and tRP 2 run in the background; refresh fits between bursts'}})


# ------------------------------------------------------------ display
def lcd_line():
    emit('lcd_line', {'signal': [
        {'name': 'pix_ce', 'wave': 'p.|..|..|..|..'},
        {'name': 'hc', 'wave': '2.|3.|4.|5.|2.', 'data': ['0', '41', '43', '523', '0']},
        {'name': 'LCD_HS', 'wave': '0.|1.|..|..|0.'},
        {'name': 'LCD_DE', 'wave': '0.|..|1.|0.|..'},
        {'name': 'LCD RGB', 'wave': 'x.|..|5.|x.|..', 'data': ['480 pixels']},
        {'name': 'fetch line y+1', 'wave': '0.|1.|0.|..|..', 'data': []},
    ], 'config': {'hscale': 1},
        'head': {'text': 'one line: 525 pixel clocks at 9 MHz = 58.3 µs (sync 41, back porch 2, active 480, front porch 2)'}})


def lcd_frame():
    emit('lcd_frame', {'signal': [
        {'name': 'line', 'wave': '2.|3.|4.|5.|2.', 'data': ['0', '10', '12', '284', '0']},
        {'name': 'LCD_VS', 'wave': '0.|1.|..|..|0.'},
        {'name': 'active', 'wave': '0.|..|1.|0.|..'},
        {'name': 'FB_BASE latch', 'wave': '10|..|..|..|10'},
        {'name': 'VIS update', 'wave': '0.|..|..|10|..'},
        {'name': 'IRQ vsync', 'wave': '0.|..|..|10|..'},
    ], 'config': {'hscale': 1},
        'head': {'text': 'one frame: 286 lines = 16.7 ms, 59.9 Hz; buffers swap and bars decay at the start of the vertical blank'}})


def text_pipe():
    emit('text', {'signal': [
        {'name': 'clk_sys', 'wave': 'p...........'},
        {'name': 'pix_ce', 'wave': '010....10...'},
        {'name': 'x', 'wave': '=.....=.....', 'data': ['x = 8c + 6', 'x = 8c + 7']},
        {'name': 'text RAM rd', 'wave': 'x.=x........', 'data': ['cell c+1']},
        {'name': 'font ROM rd', 'wave': 'x..=x.......', 'data': ['glyph row']},
        {'name': 'shift reg load', 'wave': '0.......10..'},
        {'name': 'pixel', 'wave': '4.....5.....', 'data': ['fg / bg / L1 / L0', 'next']},
    ], 'config': {'hscale': 1},
        'head': {'text': 'text layer: the next cell and its glyph row are read during the last pixels of the current cell (6 clk_sys per pixel)'}})


def blit():
    emit('blit', {'signal': [
        {'name': 'clk_sys', 'wave': 'p.............'},
        {'name': 'cmd wr', 'wave': '010...........'},
        {'name': 'op', 'wave': 'x3............', 'data': ['FILL x 12..467, y 160..251, 0x0841']},
        {'name': 'grant (P1)', 'wave': '0.1......0.1..'},
        {'name': 'sdram', 'wave': 'x.=8888888=x=8', 'data': ['ACT', 'WR', 'WR', 'WR', '…', '…', '…', 'WR', 'PRE', 'ACT', 'WR']},
        {'name': 'BUSY', 'wave': '01............'},
    ], 'config': {'hscale': 1},
        'head': {'text': 'blitter FILL: one row per burst (≤ 64 words, here 228), line fetch can take the port between rows'}})


# ------------------------------------------------------------ SD, UART, GPIO
def sd_bits():
    emit('sd_bits', {'signal': [
        {'name': 'CS', 'wave': '1.0..............'},
        {'name': 'SCK', 'wave': '0..p.......0.....'},
        {'name': 'MOSI', 'wave': 'x..========x.....', 'data': ['0', '1', '0', '1', '0', '0', '0', '1']},
        {'name': 'MISO', 'wave': 'z..========z.....', 'data': ['b7', 'b6', 'b5', 'b4', 'b3', 'b2', 'b1', 'b0']},
        {'name': 'DATA rd', 'wave': '0..........10....'},
    ], 'config': {'hscale': 0.9},
        'head': {'text': 'SPI mode 0: MOSI changes on the falling SCK edge, MISO is sampled on the rising edge, MSB first'}})


def sd_cmd17():
    emit('sd_cmd17', {'signal': [
        {'name': 'CS', 'wave': '10................|.1'},
        {'name': 'MOSI', 'wave': 'x3.....=..........|x.', 'data': ['CMD17 0x51, ARG, CRC', '0xFF …']},
        {'name': 'MISO', 'wave': 'z.......=..4..5...|6z', 'data': ['0xFF', 'R1 0x00', 'token 0xFE', 'CRC16']},
        {'name': 'buffer we', 'wave': '0.............1...|0.'},
        {'name': 'STATUS.BUSY', 'wave': '01................|0.'},
    ], 'config': {'hscale': 1},
        'head': {'text': 'block read: command, R1, wait for the 0xFE token, 512 bytes into the sector buffer, CRC16 check'}})


def uart():
    emit('uart', {'signal': [
        {'name': 'TX', 'wave': '1.0========1.', 'data': ['d0', 'd1', 'd2', 'd3', 'd4', 'd5', 'd6', 'd7']},
        {'name': 'bit', 'wave': 'x.===========', 'data': ['start', '0', '1', '2', '3', '4', '5', '6', '7', 'stop', 'idle']},
    ], 'config': {'hscale': 1},
        'head': {'text': '8N1 at 115 200 baud: DIV = 468 (54 MHz / 469 = 115 139 baud, −0.05 %); 1 Mbaud: DIV = 53'}})


def key():
    emit('key', {'signal': [
        {'name': 'S2 pin', 'wave': '0.1010.1........|.0.10...'},
        {'name': 'sync', 'wave': '0..1010.1.......|..0.10..'},
        {'name': 'stable 5 ms', 'wave': '0........10.....|.......10'},
        {'name': 'level', 'wave': '0........1......|.......0'},
        {'name': 'press ev', 'wave': '0........10.....|........'},
        {'name': 'long ev', 'wave': '0...............|10......'},
    ], 'config': {'hscale': 0.9},
        'head': {'text': 'debouncer: 5 ms of stable input (270 000 clocks) changes the level; 600 ms held gives a long-press event'}})


def ws2812():
    emit('ws2812', {'signal': [
        {'name': 'DIN', 'wave': '0.1.0.....1...0...1.0.....|0.......', 'node': '..a.b.....c...d'},
        {'name': 'bit', 'wave': 'x.3.........4.......3.....|5.......', 'data': ['0', '1', '0', 'reset ≥ 50 µs']},
    ], 'edge': ['a<->b 0.35 µs', 'c<->d 0.7 µs'], 'config': {'hscale': 0.8},
        'head': {'text': 'WS2812: 24 bits GRB, 1.25 µs per bit (68 clk_sys); the firmware writes GPIO.RGB, the driver sends it at the next frame'}})


def enc():
    emit('enc', {'signal': [
        {'name': 'CLK (A)', 'wave': '1.0...1...0...1.'},
        {'name': 'DT (B)', 'wave': '1...0...1...0...'},
        {'name': 'state', 'wave': '=.=.=.=.=.=.=.=.', 'data': ['11', '01', '00', '10', '11', '01', '00', '10']},
        {'name': 'ENC count', 'wave': '=.......=.......', 'data': ['5', '6']},
    ], 'config': {'hscale': 0.9},
        'head': {'text': 'KY-040: one detent = one full Gray cycle; the decoder counts ±1 per detent, the firmware reads and clears'}})


if __name__ == '__main__':
    reset(); bus(); getbits(); huff(); requant(); l3sched(); synslot(); imdct()
    pcmcdc(); i2s(); audstart(); sdram_rd(); sdram_wr(); lcd_line(); lcd_frame(); text_pipe(); blit()
    sd_bits(); sd_cmd17(); uart(); key(); ws2812(); enc()
