/* GUI on the 480x272 LCD: framebuffer panels (blitter), text layer, spectrum bars, big digits. */
#include "gui.h"
#include "lib.h"
#include "player.h"
#include "playlist.h"
#include "app.h"
#include "hal/hw.h"
#include "hal/disp.h"
#include "hal/aud.h"
#include "hal/gpio.h"
#include "hal/sd.h"
#include "hal/l3d_regs.h"
#include "gui/bigdigits.h"

const char *const page_names[PG_COUNT] = { "now", "browse", "eq", "sys" };
const char *const eq_preset_names[] = { "flat", "rock", "pop", "jazz", "classical", "bass", "vocal", 0 };
static const int8_t eq_presets[7][10] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { 3, 2, -1, -2, -1, 1, 2, 3, 3, 3 }, { -1, 1, 2, 3, 2, 0, -1, -1, -1, -1 },
    { 2, 1, 0, 1, -1, -1, 0, 1, 2, 2 }, { 3, 2, 1, 1, 0, 0, 0, 1, 2, 3 }, { 5, 4, 3, 1, 0, 0, 0, 0, 0, 0 },
    { -2, -1, 0, 2, 3, 3, 2, 1, 0, -1 } };
int gui_page_cur = PG_NOW;
int gui_vis_style = 0;

/* palette indices of the "neon" theme */
enum { C_NONE, C_TEXT, C_DIM, C_PINK, C_CYAN, C_YEL, C_GRN, C_RED, C_PANEL, C_BAR, C_SEL, C_ORG, C_VIO, C_CHIP, C_BLACK, C_WHITE };
static const uint16_t pal[16] = {
    0, RGB(232, 236, 248), RGB(120, 132, 168), RGB(255, 79, 154), RGB(56, 224, 255), RGB(255, 216, 74),
    RGB(74, 224, 138), RGB(255, 80, 80), RGB(20, 28, 60), RGB(11, 18, 48), RGB(42, 76, 168), RGB(255, 154, 58),
    RGB(176, 124, 255), RGB(44, 56, 104), RGB(0, 0, 0), RGB(255, 255, 255) };
#define BG_TOP  RGB(6, 10, 30)
#define BG_BOT  RGB(18, 24, 72)
#define PANEL   RGB(20, 28, 60)
#define BAR     RGB(11, 18, 48)

#define DIGITS  ASSETS                     /* 13 glyphs x 64 bytes */
#define RECORD  (ASSETS + 1024)            /* 128x128 1-bpp disc, 16 bytes per row */

static int sel;                            /* browse selection / settings item */
static int top;                            /* browse first visible row */
static uint32_t last_sec = ~0u, last_prog = ~0u, last_ms_draw;
static int marquee_k, marquee_px, marquee_len;
static char time_str[8];

/* ------------------------------------------------------------------ helpers */
static void fmt_time(char *b, uint32_t ms)
{
    uint32_t s = ms / 1000;
    snprintf(b, 8, "%02u:%02u", s / 60 > 99 ? 99 : s / 60, s % 60);
}
static int utf8_len(const char *s) { int n = 0; while (*s) { utf8_next(&s); n++; } return n; }
static const char *utf8_skip(const char *s, int k) { while (k-- > 0 && *s) utf8_next(&s); return s; }

static void big_text(int x, int y, const char *s)
{
    for (; *s; s++, x += 16) {
        int g = (*s >= '0' && *s <= '9') ? *s - '0' : *s == ':' ? 10 : *s == '/' ? 11 : 12;
        blt_expand(x, y, 16, 32, DIGITS + 64 * g, 2, pal[C_WHITE], PANEL, 0);
    }
}

static void status_bar(const char *where)
{
    blt_fill(0, 0, 480, 16, BAR);
    txt_clear(0, 1);
    txt_cell(0, 1, 0x07, C_PINK, C_NONE);
    txt_put(0, 3, 8, "NanoMP3", C_TEXT, C_NONE);
    txt_put(0, 12, 26, where, C_DIM, C_NONE);
}
static void status_update(void)
{
    char b[24];
    uint32_t s = ms_now() / 1000;
    txt_cell(0, 39, 0x09, sd_info.present ? C_GRN : C_RED, C_NONE);
    txt_cell(0, 42, 0x08, C_CYAN, C_NONE);
    snprintf(b, sizeof b, "%2u", aud.vol);
    txt_put(0, 43, 3, b, C_TEXT, C_NONE);
    snprintf(b, sizeof b, "%02u:%02u:%02u", (s / 3600) % 100, (s / 60) % 60, s % 60);
    txt_put(0, 50, 9, b, C_DIM, C_NONE);
}
static void footer(int row, const char *s)
{
    blt_fill(0, row * 16, 480, 16, BAR);
    txt_clear(row, 1);
    txt_put(row, 1, 58, s, C_DIM, C_NONE);
}

/* ------------------------------------------------------------------ init */
void gui_init(void)
{
    disp_init();
    for (int i = 0; i < 16; i++) REG(DISP_PAL(i)) = pal[i] | (i == C_SEL ? 0x10000u : 0);
    /* spectrum gradient: pink at the top to cyan at the bottom */
    for (int i = 0; i < 32; i++) {
        int t = i > 39 ? 39 : i;
        int r = 255 + (56 - 255) * t / 39, g = 79 + (224 - 79) * t / 39, b = 154 + (255 - 154) * t / 39;
        REG(DISP_GRAD(i)) = RGB(r, g, b);
    }
    REG(DISP_VIS_POS) = 16 | (168u << 16);
    REG(DISP_VIS_SIZE) = 448 | (80u << 16);
    REG(DISP_VIS_BARS) = 32 | (14u << 8) | (3u << 16) | (1u << 24);
    REG(DISP_VIS_DECAY) = 2 | (1u << 8) | (18u << 16);
    REG(DISP_VIS_OFF) = 108;
    REG(DISP_VIS_PEAKC) = RGB(255, 255, 255);
    /* assets: big digits and the record disc */
    uint8_t *dg = (uint8_t *)(uintptr_t)DIGITS;
    for (int g = 0; g < 13; g++) for (int i = 0; i < 64; i++) dg[64 * g + i] = BIGDIGITS[g][i];
    uint8_t *rec = (uint8_t *)(uintptr_t)RECORD;
    for (int y = 0; y < 128; y++)
        for (int xb = 0; xb < 16; xb++) {
            uint8_t v = 0;
            for (int b = 0; b < 8; b++) {
                int dx = 2 * (xb * 8 + b) - 127, dy = 2 * y - 127, d = dx * dx + dy * dy;
                int on = d < 118 * 118 && d > 44 * 44 && !((d >> 9) % 7 == 0 && d > 56 * 56);
                on |= d < 8 * 8;
                v |= on << (7 - b);
            }
            rec[16 * y + xb] = v;
        }
    REG(DISP_CTRL) = DC_EN | DC_FB | DC_TEXT;
    gui_page(PG_NOW);
}

/* ------------------------------------------------------------------ Now Playing */
static void now_text(void)
{
    const tags_t *t = &pl.tags;
    const char *title = t->title[0] ? t->title : pl.name[0] ? pl.name : "No track";
    marquee_len = utf8_len(title);
    marquee_k = 0; marquee_px = 0;
    disp_scroll(2, 0, 0);
    txt_put(2, 19, 40, title, C_TEXT, C_NONE);
    txt_put(3, 19, 40, t->artist[0] ? t->artist : (pl.idx >= 0 ? pls.cwd : ""), C_CYAN, C_NONE);
    char b[64];
    snprintf(b, sizeof b, "%s%s%s%s%s", t->album, t->year[0] ? "  " : "", t->year, t->track[0] ? "  #" : "", t->track);
    txt_put(4, 19, 40, b, C_DIM, C_NONE);
    txt_clear(6, 1);
    if (pl.hdr.hz) {
        static const char *const modes[4] = { "Stereo", "Joint St", "Dual", "Mono" };
        int c = 19;
        snprintf(b, sizeof b, " MPEG-%s L3 ", pl.hdr.ver == 1 ? "1" : pl.hdr.ver == 2 ? "2" : "2.5");
        c += txt_put(6, c, 12, b, C_TEXT, C_CHIP) + 1;
        snprintf(b, sizeof b, pl.vbr ? " VBR " : " %uk ", pl.hdr.kbps);
        c += txt_put(6, c, 6, b, C_TEXT, C_CHIP) + 1;
        snprintf(b, sizeof b, " %u.%u kHz ", pl.hdr.hz / 1000, (pl.hdr.hz % 1000) / 100);
        c += txt_put(6, c, 11, b, C_TEXT, C_CHIP) + 1;
        snprintf(b, sizeof b, " %s ", modes[pl.hdr.mode]);
        txt_put(6, c, 10, b, C_TEXT, C_CHIP);
    }
    char d[8];
    fmt_time(d, pl.dur_ms);
    snprintf(b, sizeof b, "/ %s", d);
    txt_put(8, 30, 8, b, C_DIM, C_NONE);
    last_sec = ~0u; last_prog = ~0u;
}

static void draw_now(void)
{
    status_bar(pls.cwd);
    blt_grad(16, 24, 128, 128, pal[C_PINK], pal[C_VIO]);
    blt_expand(16, 24, 128, 128, RECORD, 16, RGB(14, 10, 30), 0, 1);
    blt_fill(144, 112, 328, 48, PANEL);
    blt_fill(152, 152, 312, 4, pal[C_CHIP]);
    now_text();
    footer(16, "S1 \x01/\x02  S2 next  hold S2 browse  hold S1 page  knob volume");
    REG(DISP_CTRL) = DC_EN | DC_FB | DC_TEXT | (gui_vis_style < 2 ? DC_VIS : 0) | (gui_vis_style == 1 ? DC_SEG : 0);
}

static void now_frame(void)
{
    uint32_t pos = player_pos_ms();
    uint32_t sec = pos / 1000;
    if (sec != last_sec) {
        last_sec = sec;
        fmt_time(time_str, pos);
        big_text(152, 120, time_str);
    }
    uint32_t prog = pl.dur_ms ? muldiv(pos > pl.dur_ms ? pl.dur_ms : pos, 312, pl.dur_ms) : 0;
    if (prog != last_prog) {
        if (prog < last_prog || last_prog == ~0u) blt_fill(152, 152, 312, 4, pal[C_CHIP]);
        blt_fill(152, 152, prog, 4, pal[C_PINK]);
        last_prog = prog;
    }
    uint8_t icon = pl.state == PS_PAUSE ? 0x02 : (pl.state == PS_IDLE ? 0x03 : 0x01);
    txt_cell(8, 55, icon, pl.state == PS_PAUSE ? C_YEL : C_PINK, C_NONE);
    /* marquee: pixel scroll within the title cells, one character per 8 pixels */
    if (marquee_len > 40) {
        if (++marquee_px == 8) {
            marquee_px = 0;
            marquee_k = (marquee_k + 1) % (marquee_len + 4);
            const char *t = pl.tags.title[0] ? pl.tags.title : pl.name;
            char buf[160];
            const char *s = utf8_skip(t, marquee_k);
            snprintf(buf, sizeof buf, "%s    %s", s, t);
            txt_put(2, 19, 41, buf, C_TEXT, C_NONE);
        }
        disp_scroll(2, 19, marquee_px);
    }
}

/* ------------------------------------------------------------------ Browse */
#define BROWSE_ROWS 13
static void browse_list(void)
{
    if (sel >= pls.count) sel = pls.count - 1;
    if (sel < 0) sel = 0;
    if (sel < top) top = sel;
    if (sel >= top + BROWSE_ROWS) top = sel - BROWSE_ROWS + 1;
    for (int r = 0; r < BROWSE_ROWS; r++) {
        int i = top + r, row = r + 2;
        const dent_t *e = pls_get(i);
        uint8_t bg = i == sel ? C_SEL : C_NONE;
        if (!e) { txt_put(row, 1, 56, "", C_TEXT, C_NONE); continue; }
        int playing = pl.idx == i && pl.state != PS_IDLE;
        txt_cell(row, 1, playing ? 0x01 : ' ', C_PINK, bg);
        txt_cell(row, 2, e->dir ? 0x06 : 0x07, e->dir ? C_YEL : C_CYAN, bg);
        txt_cell(row, 3, ' ', C_TEXT, bg);
        txt_put(row, 4, 43, e->name, playing ? C_PINK : C_TEXT, bg);
        char b[12];
        if (e->dir) b[0] = 0;
        else if (e->size >= 1048576) snprintf(b, sizeof b, "%u.%u MB", e->size >> 20, ((e->size >> 10) & 1023) * 10 / 1024);
        else snprintf(b, sizeof b, "%u kB", e->size >> 10);
        txt_put(row, 47, 10, "", C_DIM, bg);
        txt_put(row, 57 - strlen(b), strlen(b), b, C_DIM, bg);
    }
    /* scroll bar */
    blt_fill(468, 32, 4, 16 * BROWSE_ROWS, pal[C_CHIP]);
    if (pls.count > BROWSE_ROWS) {
        int h = 16 * BROWSE_ROWS * BROWSE_ROWS / pls.count, y = 16 * BROWSE_ROWS * top / pls.count;
        blt_fill(468, 32 + y, 4, h < 8 ? 8 : h, pal[C_PINK]);
    } else blt_fill(468, 32, 4, 16 * BROWSE_ROWS, pal[C_PINK]);
}
static void draw_browse(void)
{
    status_bar(pls.cwd);
    blt_fill(8, 30, 464, 16 * BROWSE_ROWS + 4, PANEL);
    txt_clear(1, 15);
    char b[40];
    snprintf(b, sizeof b, "%d entries", pls.count);
    txt_put(1, 1, 20, b, C_DIM, C_NONE);
    sel = pl.idx >= 0 ? pl.idx : 0;
    top = sel > 6 ? sel - 6 : 0;
    browse_list();
    footer(16, "S1 down  S2 open/play  hold S2 back  knob scroll");
    REG(DISP_CTRL) = DC_EN | DC_FB | DC_TEXT;
}

/* ------------------------------------------------------------------ Settings / EQ */
enum { IT_PRESET = 10, IT_VOL, IT_REP, IT_SHUF, IT_VIS, IT_CLK, IT_N };
static int eq_preset;
void gui_set_eq_preset(int p)
{
    eq_preset = p;
    for (int i = 0; i < 10; i++) pl.fe.eq[i] = eq_presets[p][i];
}
static void eq_column(int b)
{
    static const char *const f[10] = { "31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
    int v = pl.fe.eq[b];                   /* -8..+8 steps of 1.5 dB */
    int h = (v + 8) * 64 / 16;             /* 0..64 eighths of a cell over 8 rows */
    int c = 2 + 4 * b;
    uint8_t col = sel == b ? C_PINK : C_CYAN;
    for (int r = 0; r < 8; r++) {
        int fill = h - 8 * (7 - r);
        uint8_t g = fill >= 8 ? 0x7F : fill <= 0 ? (r == 4 ? '-' : ' ') : 0x10 + fill - 1;
        txt_cell(2 + r, c, g, fill > 0 ? col : C_CHIP, C_NONE);
        txt_cell(2 + r, c + 1, g, fill > 0 ? col : C_CHIP, C_NONE);
    }
    txt_put(10, c - 1 + (strlen(f[b]) < 3), 4, f[b], sel == b ? C_PINK : C_DIM, C_NONE);
    if (sel == b) {
        int db10 = v * 15, a = db10 < 0 ? -db10 : db10;
        txt_printf(12, 2, 36, C_TEXT, C_NONE, "%s Hz  %c%d.%d dB", f[b], v < 0 ? '-' : '+', a / 10, a % 10);
    }
}
static void settings_items(void)
{
    static const char *const rep[3] = { "off", "one", "all" }, *const vis[3] = { "bars", "segments", "off" };
    char b[32];
    for (int i = IT_PRESET; i < IT_N; i++) {
        int row = 2 + (i - IT_PRESET) * 2;
        uint8_t bg = sel == i ? C_SEL : C_NONE;
        const char *name = "", *val = b;
        switch (i) {
        case IT_PRESET: name = "Preset"; val = eq_preset_names[eq_preset]; break;
        case IT_VOL: name = "Volume"; snprintf(b, sizeof b, "%u", aud.vol); break;
        case IT_REP: name = "Repeat"; val = rep[pls.repeat]; break;
        case IT_SHUF: name = "Shuffle"; val = pls.shuffle ? "on" : "off"; break;
        case IT_VIS: name = "Visual"; val = vis[gui_vis_style]; break;
        case IT_CLK: name = "Clock"; val = aud.force_nco ? "NCO" : "MS5351"; break;
        }
        txt_put(row, 43, 8, name, C_DIM, bg);
        txt_put(row, 51, 8, val, sel == i ? C_PINK : C_TEXT, bg);
    }
}
static void draw_eq(void)
{
    status_bar("Settings");
    blt_fill(8, 24, 328, 176, PANEL);
    blt_fill(336 + 8, 24, 136, 176, PANEL);
    txt_clear(1, 15);
    txt_put(1, 1, 30, "Equalizer (dB)", C_TEXT, C_NONE);
    txt_put(1, 43, 16, "Options", C_TEXT, C_NONE);
    for (int b = 0; b < 10; b++) eq_column(b);
    settings_items();
    txt_put(14, 1, 58, "NanoMP3 1.0  PicoRV32 + L3D on Tang Nano 20K", C_DIM, C_NONE);
    footer(16, "S1 next item  S2 change  hold S2 back  knob adjust");
    REG(DISP_CTRL) = DC_EN | DC_FB | DC_TEXT;
}
static void eq_adjust(int d)
{
    if (sel < 10) {
        int v = pl.fe.eq[sel] + d;
        if (v < -8) v = -8;
        if (v > 8) v = 8;
        pl.fe.eq[sel] = v;
        eq_column(sel);
        return;
    }
    switch (sel) {
    case IT_PRESET: gui_set_eq_preset((eq_preset + (d > 0 ? 1 : 6)) % 7); for (int b = 0; b < 10; b++) eq_column(b); break;
    case IT_VOL: aud_set_vol(aud.vol + d); app_event("VOL %u", aud.vol); break;
    case IT_REP: pls.repeat = (pls.repeat + (d > 0 ? 1 : 2)) % 3; break;
    case IT_SHUF: pls_set_shuffle(!pls.shuffle); break;
    case IT_VIS: gui_vis_style = (gui_vis_style + (d > 0 ? 1 : 2)) % 3; break;
    case IT_CLK: aud.force_nco = !aud.force_nco; break;
    }
    settings_items();
}

/* ------------------------------------------------------------------ System */
static void draw_sys(void)
{
    status_bar("System");
    blt_fill(8, 24, 464, 224, PANEL);
    txt_clear(1, 15);
    REG(DISP_CTRL) = DC_EN | DC_FB | DC_TEXT;
    last_ms_draw = 0;
}
static void sys_frame(void)
{
    if (ms_now() - last_ms_draw < 500) return;
    last_ms_draw = ms_now();
    const app_stats_t *s = &app_stats;
    txt_printf(2, 2, 56, C_TEXT, C_NONE, "Frames %u   errors %u   resyncs %u   skipped %u", pl.total_fed, pl.fe.errors + pl.errors, pl.resyncs, pl.fe.skipped);
    txt_printf(3, 2, 56, C_TEXT, C_NONE, "L3D load %u.%u%%  (SPE %u.%u  SYN %u.%u)", s->l3d_pm / 10, s->l3d_pm % 10, s->spe_pm / 10, s->spe_pm % 10, s->syn_pm / 10, s->syn_pm % 10);
    txt_printf(4, 2, 56, C_TEXT, C_NONE, "CPU load %u.%u%%   granules %u   saturations %u", s->cpu_pm / 10, s->cpu_pm % 10, REG(L3D_BASE + L3D_GRANULES), REG(L3D_BASE + L3D_SATCNT));
    txt_printf(5, 2, 56, C_TEXT, C_NONE, "PCM FIFO %4u / 1024   underruns %u", aud_level(), REG(AUD_UNDERRUN));
    txt_printf(6, 2, 56, C_TEXT, C_NONE, "Reservoir %u bytes   state %u", pl.fe.valid, pl.state);
    txt_printf(8, 2, 56, C_CYAN, C_NONE, "SD %s  %u MB  reads %u  errors %u", sd_info.present ? (sd_info.sdhc ? "SDHC" : "SDSC") : "none", sd_info.sectors >> 11, sd_info.reads, sd_info.errors);
    txt_printf(9, 2, 56, C_CYAN, C_NONE, "Clock pin 11 %u kHz   pin 13 %u kHz", REG(SYS_CLKMON44), REG(SYS_CLKMON48));
    txt_printf(10, 2, 56, C_CYAN, C_NONE, "Audio clock %s  D/2 %u  %u Hz", aud.fam == 2 ? "NCO" : aud.fam ? "48k family" : "44.1k family", aud.half, aud.hz);
    uint32_t pk = REG(AUD_PEAK);
    int l = (pk & 0xFFFF) >> 10, r = (pk >> 16) >> 10;
    txt_put(12, 2, 4, "L", C_DIM, C_NONE);
    txt_put(13, 2, 4, "R", C_DIM, C_NONE);
    for (int i = 0; i < 32; i++) {
        txt_cell(12, 4 + i, i < l ? 0x7F : ' ', i < 24 ? C_GRN : i < 29 ? C_YEL : C_RED, C_NONE);
        txt_cell(13, 4 + i, i < r ? 0x7F : ' ', i < 24 ? C_GRN : i < 29 ? C_YEL : C_RED, C_NONE);
    }
    uint32_t up = ms_now() / 1000;
    txt_printf(14, 2, 56, C_DIM, C_NONE, "Uptime %u:%02u:%02u", up / 3600, (up / 60) % 60, up % 60);
}

/* ------------------------------------------------------------------ page switching and input */
void gui_page(int p)
{
    gui_page_cur = p;
    blt_grad(0, 0, 480, 272, BG_TOP, BG_BOT);
    txt_clear(0, TXT_ROWS);
    for (int r = 0; r < TXT_ROWS; r++) disp_scroll(r, 0, 0);
    if (p == PG_NOW) draw_now();
    else if (p == PG_BROWSE) draw_browse();
    else if (p == PG_EQ) { sel = 0; draw_eq(); }
    else draw_sys();
    status_update();
}

void gui_refresh(void)
{
    if (gui_page_cur == PG_EQ) { for (int b = 0; b < 10; b++) eq_column(b); settings_items(); }
    status_update();
}

void gui_track_changed(void)
{
    if (gui_page_cur == PG_NOW) now_text();
    else if (gui_page_cur == PG_BROWSE) browse_list();
}

static uint32_t vol_popup;
void gui_frame(void)
{
    static uint32_t last_status;
    if (ms_now() - last_status >= 1000) { last_status = ms_now(); status_update(); }
    if (gui_page_cur == PG_NOW) now_frame();
    else if (gui_page_cur == PG_SYS) sys_frame();
    if (vol_popup && ms_now() - vol_popup > 1200) {
        vol_popup = 0;
        if (gui_page_cur == PG_NOW) txt_put(5, 19, 40, "", C_TEXT, C_NONE);
    }
}

static void browse_open(void)
{
    const dent_t *e = pls_get(sel);
    if (!e) return;
    if (e->dir) {
        char name[120];
        strcpy(name, e->name);
        if (pls_scan(name) == 0) { sel = 0; top = 0; draw_browse(); }
    } else app_play(sel);
}

void gui_input(uint32_t ev, int enc)
{
    uint32_t press = ev & 7, lng = (ev >> 16) & 7;
    if (press & KEY_ENC) press = (press & ~KEY_ENC) | KEY_S2;   /* the encoder button acts as S2 */
    if (lng & KEY_S1) { gui_page((gui_page_cur + 1) % PG_COUNT); app_event("PAGE %s", page_names[gui_page_cur]); return; }
    switch (gui_page_cur) {
    case PG_NOW:
        if (press & KEY_S1) app_toggle_pause();
        if (press & KEY_S2) app_next(1);
        if (lng & KEY_S2) gui_page(PG_BROWSE);
        if (enc) {
            aud_set_vol(aud.vol + enc);
            txt_put(5, 19, 7, "Volume", C_DIM, C_NONE);
            for (int i = 0; i < 31; i++) txt_cell(5, 26 + i, i < aud.vol ? 0x16 : 0x10, i < aud.vol ? C_CYAN : C_CHIP, C_NONE);
            vol_popup = ms_now() | 1;
            app_event("VOL %u", aud.vol);
            status_update();
        }
        break;
    case PG_BROWSE:
        if (press & KEY_S1) { sel = (sel + 1) % (pls.count ? pls.count : 1); browse_list(); }
        if (press & KEY_S2) browse_open();
        if (lng & KEY_S2) {
            if (strcmp(pls.cwd, "/")) { pls_scan(".."); sel = 0; top = 0; draw_browse(); }
            else gui_page(PG_NOW);
        }
        if (enc) { sel += enc; browse_list(); }
        break;
    case PG_EQ:
        if (press & KEY_S1) {
            int old = sel;
            sel = (sel + 1) % IT_N;
            if (old < 10) eq_column(old);
            if (sel < 10) eq_column(sel); else txt_clear(12, 1);
            settings_items();
        }
        if (press & KEY_S2) eq_adjust(1);
        if (lng & KEY_S2) gui_page(PG_NOW);
        if (enc) eq_adjust(enc);
        break;
    default:
        if (press & KEY_S1) gui_page(PG_NOW);
        if (press & KEY_S2) app_stats_reset();
        if (lng & KEY_S2) gui_page(PG_NOW);
        break;
    }
}
