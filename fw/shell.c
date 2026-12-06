/* Command interface on the UART: one command per line, data lines, then OK or ERR <code> <text>. */
#include "app.h"
#include "lib.h"
#include "player.h"
#include "playlist.h"
#include "gui.h"
#include "hal/hw.h"
#include "hal/uart.h"
#include "hal/aud.h"
#include "hal/sd.h"
#include "hal/l3d_regs.h"
#include "ff/ff.h"

int shell_busy;
static char line[160];
static int llen;
static char evq[4][72];
static int evn;
static uint32_t new_baud;

static const char *const errtxt[9] = { "", "syntax", "unknown command", "bad argument", "not found",
    "no MP3 frames", "SD or file system error", "not possible in this state", "out of range" };

void app_event(const char *fmt, ...)
{
    if (!app_events_on) return;
    char b[72];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (shell_busy) { if (evn < 4) strcpy(evq[evn++], b); return; }
    printf("! %s\n", b);
}
void shell_flush_events(void)
{
    for (int i = 0; i < evn; i++) printf("! %s\n", evq[i]);
    evn = 0;
}

/* ------------------------------------------------------------------ helpers */
static int split(char *s, char **argv, int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        if (*s == '"') {
            argv[n++] = ++s;
            while (*s && *s != '"') s++;
            if (!*s) return -1;
            *s++ = 0;
        } else {
            argv[n++] = s;
            while (*s && *s != ' ' && *s != '\t') s++;
            if (*s) *s++ = 0;
        }
    }
    return n;
}
static int num(const char *s, long *v)
{
    const char *e;
    *v = strtol_simple(s, &e);
    return *e == 0 && e != s;
}
static void print_time(uint32_t ms)
{
    printf("%02u:%02u.%u", ms / 60000, (ms / 1000) % 60, (ms / 100) % 10);
}

/* ------------------------------------------------------------------ commands */
static int c_help(int argc, char **argv);
static int c_ver(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("NanoMP3 1.0 (" __DATE__ ") PicoRV32 @ %u MHz, L3D id %x, SD: %s %u MB\n", CLK_HZ / 1000000,
           REG(L3D_BASE + L3D_ID), sd_info.present ? (sd_info.sdhc ? "SDHC" : "SDSC") : "none", sd_info.sectors >> 11);
    return 0;
}
static int c_ls(int argc, char **argv)
{
    if (argc > 1) { int e = pls_scan(argv[1]); if (e) return e; }
    for (int i = 0; i < pls.count; i++) {
        const dent_t *d = pls_get(i);
        if (d->dir) printf("%3d D - %s\n", i, d->name);
        else printf("%3d F %u %s\n", i, d->size, d->name);
    }
    return 0;
}
static int c_cd(int argc, char **argv) { return argc < 2 ? 1 : pls_scan(argv[1]); }
static int c_pwd(int argc, char **argv) { (void)argc; (void)argv; printf("%s\n", pls.cwd); return 0; }
static int c_play(int argc, char **argv)
{
    if (argc < 2) { if (pl.state == PS_PAUSE) { player_pause(0); app_event("RESUME"); return 0; } return pl.state == PS_IDLE ? app_play(pls_next(-1, 1)) : 0; }
    long n;
    int idx = num(argv[1], &n) ? (int)n : pls_find(argv[1]);
    if (idx < 0 || idx >= pls.count) return 4;
    if (pls_get(idx)->dir) return 3;
    return app_play(idx);
}
static int c_pause(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (pl.state == PS_PAUSE) { player_pause(0); app_event("RESUME"); return 0; }
    if (pl.state != PS_PLAY && pl.state != PS_PRIME) return 7;
    player_pause(1); app_event("PAUSE");
    return 0;
}
static int c_stop(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (pl.state == PS_IDLE) return 7;
    player_stop(); app_event("STOP"); gui_track_changed();
    return 0;
}
static int c_next(int argc, char **argv) { (void)argc; (void)argv; return app_next(1); }
static int c_prev(int argc, char **argv) { (void)argc; (void)argv; return app_prev(); }
static int c_seek(int argc, char **argv)
{
    if (argc < 2) return 1;
    const char *s = argv[1], *e;
    int rel = (*s == '+' || *s == '-') ? (*s == '+' ? 1 : -1) : 0;
    if (rel) s++;
    long a = strtol_simple(s, &e), ms;
    if (*e == ':') { long b = strtol_simple(e + 1, &e); ms = (a * 60 + b) * 1000; } else ms = a * 1000;
    if (*e) return 3;
    long cur = player_pos_ms();
    if (rel) ms = cur + rel * ms;
    if (ms < 0) ms = 0;
    int r = player_seek_ms(ms);
    if (r) return r;
    print_time(ms); printf("\n");
    return 0;
}
static int c_vol(int argc, char **argv)
{
    long v;
    if (argc < 2) { printf("%u\n", aud.vol); return 0; }
    if (!num(argv[1], &v)) return 3;
    if (v < 0 || v > 31) return 8;
    aud_set_vol(v);
    gui_refresh();
    app_event("VOL %u", aud.vol);
    return 0;
}
static int c_eq(int argc, char **argv)
{
    if (argc == 2) {
        for (int p = 0; eq_preset_names[p]; p++) if (!strcmp(argv[1], eq_preset_names[p])) { gui_set_eq_preset(p); goto show; }
        return 3;
    }
    if (argc == 3) {
        long b; const char *e;
        if (!num(argv[1], &b)) return 3;
        if (b < 0 || b > 9) return 8;
        const char *s = argv[2]; int neg = *s == '-';
        if (*s == '-' || *s == '+') s++;
        long db10 = strtol_simple(s, &e) * 10;
        if (*e == '.') { db10 += e[1] - '0'; e += 2; }
        if (*e) return 3;
        if (db10 > 120) return 8;
        int q = (int)((db10 + 7) / 15);
        pl.fe.eq[b] = neg ? -q : q;
    }
show:
    gui_refresh();
    for (int i = 0; i < 10; i++) {
        int d = pl.fe.eq[i] * 15;
        printf("%s%c%d.%d", i ? " " : "", d < 0 ? '-' : '+', (d < 0 ? -d : d) / 10, (d < 0 ? -d : d) % 10);
    }
    printf("\n");
    return 0;
}
static int c_mode(int argc, char **argv)
{
    static const char *const rep[3] = { "off", "one", "all" };
    if (argc == 3 && !strcmp(argv[1], "repeat")) {
        int k = -1;
        for (int i = 0; i < 3; i++) if (!strcmp(argv[2], rep[i])) k = i;
        if (k < 0) return 3;
        pls.repeat = k;
    } else if (argc == 3 && !strcmp(argv[1], "shuffle")) {
        if (strcmp(argv[2], "on") && strcmp(argv[2], "off")) return 3;
        pls_set_shuffle(!strcmp(argv[2], "on"));
    } else if (argc != 1) return 3;
    gui_refresh();
    printf("repeat %s shuffle %s\n", rep[pls.repeat], pls.shuffle ? "on" : "off");
    return 0;
}
static int c_info(int argc, char **argv)
{
    (void)argc; (void)argv;
    static const char *const modes[4] = { "stereo", "joint stereo", "dual channel", "mono" };
    if (pl.state == PS_IDLE) return 7;
    const mp3_hdr_t *h = &pl.hdr;
    uint32_t avg = pl.frames ? muldiv(pl.bits / pl.frames, h->hz, h->granules * 576) / 1000 : h->kbps;
    printf("mpeg %s layer 3, %u kbps %s, %u Hz, %s%s\n", h->ver == 1 ? "1" : h->ver == 2 ? "2" : "2.5",
           pl.vbr ? avg : h->kbps, pl.vbr ? "VBR" : "CBR", h->hz, modes[h->mode],
           h->mode == 1 ? (h->modext == 3 ? " (ms+is)" : h->modext == 2 ? " (ms)" : h->modext == 1 ? " (is)" : "") : "");
    printf("frames %u, position ", pl.total_frames);
    print_time(player_pos_ms()); printf(" / "); print_time(pl.dur_ms); printf("\n");
    return 0;
}
static int c_tag(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (pl.state == PS_IDLE) return 7;
    printf("title %s\nartist %s\nalbum %s\nyear %s\ntrack %s\n", pl.tags.title, pl.tags.artist, pl.tags.album, pl.tags.year, pl.tags.track);
    return 0;
}
static int c_stat(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "reset")) { app_stats_reset(); return 0; }
    const app_stats_t *s = &app_stats;
    printf("frames %u err %u resync %u l3d %u.%u%% (spe %u.%u syn %u.%u) cpu %u.%u%%\n", pl.total_fed,
           pl.fe.errors + pl.errors, pl.resyncs, s->l3d_pm / 10, s->l3d_pm % 10, s->spe_pm / 10, s->spe_pm % 10,
           s->syn_pm / 10, s->syn_pm % 10, s->cpu_pm / 10, s->cpu_pm % 10);
    printf("pcm %u/1024 underrun %u sd %u blocks %u errors sat %u\n", aud_level(), REG(AUD_UNDERRUN), sd_info.reads,
           sd_info.errors, REG(L3D_BASE + L3D_SATCNT));
    return 0;
}
static int c_sd(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (!sd_info.present) return 6;
    const uint8_t *c = sd_info.cid;
    printf("%s, %u MB, manufacturer %02x, product %c%c%c%c%c, rev %u.%u, serial %02x%02x%02x%02x\n",
           sd_info.sdhc ? "SDHC/SDXC" : "SDSC", sd_info.sectors >> 11, c[0], c[3], c[4], c[5], c[6], c[7],
           c[8] >> 4, c[8] & 15, c[9], c[10], c[11], c[12]);
    printf("blocks read %u, errors %u\n", sd_info.reads, sd_info.errors);
    return 0;
}
static int c_clk(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("pin11 %u kHz, pin13 %u kHz, audio %s, D/2 %u, %u Hz\n", REG(SYS_CLKMON44), REG(SYS_CLKMON48),
           aud.fam == 2 ? "NCO" : aud.fam ? "pin13" : "pin11", aud.half, aud.hz);
    return 0;
}
static int c_page(int argc, char **argv)
{
    if (argc < 2) return 1;
    for (int p = 0; p < PG_COUNT; p++) if (!strcmp(argv[1], page_names[p])) { gui_page(p); return 0; }
    return 3;
}
static int c_shot(int argc, char **argv)
{
    (void)argc; (void)argv;
    for (int r = 0; r < 17; r++) {
        char b[200], *o = b;
        for (int c = 0; c < 60; c++) {
            uint8_t g = REG(DISP_TEXT(r * 60 + c)) >> 8;
            if (g < 0x20) *o++ = g == 0 ? ' ' : '*';
            else if (g == 0x7F) *o++ = '#';
            else if (g < 0x80) *o++ = g;
            else { *o++ = 0xC0 | (g >> 6); *o++ = 0x80 | (g & 63); }
        }
        *o = 0;
        printf("%s\n", b);
    }
    return 0;
}
static int c_bench(int argc, char **argv)
{
    if (argc < 2) return 1;
    long n = 500;
    if (argc > 2 && !num(argv[2], &n)) return 3;
    char path[192];
    if (pls_join(argv[1], path, sizeof path)) return 3;
    uint32_t cyc, done, ams;
    int e = player_bench(path, n, &cyc, &done, &ams);
    if (e) return e;
    uint32_t wall_ms = cyc / (CLK_HZ / 1000);
    uint32_t x10 = wall_ms ? ams * 10 / wall_ms : 0;
    printf("%u frames, %u.%02u s audio in %u.%02u s: %u.%ux real time, %u k cycles/frame\n", done, ams / 1000,
           (ams % 1000) / 10, wall_ms / 1000, (wall_ms % 1000) / 10, x10 / 10, x10 % 10, done ? cyc / done / 1000 : 0);
    gui_track_changed();
    return 0;
}
static int c_tone(int argc, char **argv)
{
    long f, ms = 1000;
    if (argc < 2 || !num(argv[1], &f) || (argc > 2 && !num(argv[2], &ms))) return 3;
    if (pl.state != PS_IDLE) return 7;
    uint32_t fs = 44100;
    if (f <= 0 || (uint32_t)f >= fs / 2) return 8;
    /* cos(w) in Q28 by its Taylor series, then the y[n] = 2cos(w)y[n-1] - y[n-2] oscillator */
    int32_t w = (int32_t)muldiv(f, 1686629713u, fs);       /* 2*pi*f/fs in Q28 */
    int32_t w2 = (int32_t)(((int64_t)w * w) >> 28), term = 1 << 28, c = term;
    for (int k = 1; k < 9; k++) { term = (int32_t)((-(int64_t)term * w2) >> 28) / ((2 * k - 1) * (2 * k)); c += term; }
    aud_config(fs);
    aud_source_cpu(1);
    int32_t y1 = 16384, y2 = (int32_t)(((int64_t)c * 16384) >> 28);
    uint32_t total = muldiv(ms, fs, 1000), n = 0;
    while (n < total) {
        while (aud_level() < 1000 && n < total) {
            int32_t y = (int32_t)(((int64_t)2 * c * y1) >> 28) - y2;
            y2 = y1; y1 = y;
            uint16_t s = (uint16_t)y;
            REG(AUD_PCM_W) = ((uint32_t)s << 16) | s;
            n++;
            if (n == 512) aud_start();
        }
    }
    if (n < 512) aud_start();
    while (aud_level()) ;
    aud_stop();
    aud_source_cpu(0);
    return 0;
}
static int c_peek(int argc, char **argv)
{
    long a, n = 1;
    if (argc < 2 || !num(argv[1], &a) || (argc > 2 && !num(argv[2], &n))) return 3;
    for (long i = 0; i < n; i++) {
        if (i % 4 == 0) printf("%08x:", (uint32_t)a + 4 * i);
        printf(" %08x", REG((uint32_t)a + 4 * i));
        if (i % 4 == 3 || i == n - 1) printf("\n");
    }
    return 0;
}
static int c_poke(int argc, char **argv)
{
    long a, v;
    if (argc < 3 || !num(argv[1], &a) || !num(argv[2], &v)) return 3;
    REG((uint32_t)a) = (uint32_t)v;
    return 0;
}
static int c_events(int argc, char **argv)
{
    if (argc < 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) return 3;
    app_events_on = !strcmp(argv[1], "on");
    return 0;
}
static int c_baud(int argc, char **argv)
{
    long b;
    if (argc < 2 || !num(argv[1], &b) || b < 9600 || b > 3000000) return 3;
    new_baud = b;
    return 0;
}
static int c_reset(int argc, char **argv) { (void)argc; (void)argv; printf("OK\n"); REG(SYS_CTRL) = 1; return 0; }

typedef struct { const char *name; int (*fn)(int, char **); const char *usage; } cmd_t;
static const cmd_t cmds[] = {
    { "help", c_help, "help [cmd]" }, { "ver", c_ver, "ver" }, { "ls", c_ls, "ls [path]" }, { "cd", c_cd, "cd path" },
    { "pwd", c_pwd, "pwd" }, { "play", c_play, "play [idx | name]" }, { "pause", c_pause, "pause" },
    { "stop", c_stop, "stop" }, { "next", c_next, "next" }, { "prev", c_prev, "prev" },
    { "seek", c_seek, "seek [+|-]s | mm:ss" }, { "vol", c_vol, "vol [0..31]" },
    { "eq", c_eq, "eq [band dB | flat|rock|pop|jazz|classical|bass|vocal]" },
    { "mode", c_mode, "mode [repeat off|one|all | shuffle on|off]" }, { "info", c_info, "info" }, { "tag", c_tag, "tag" },
    { "stat", c_stat, "stat [reset]" }, { "sd", c_sd, "sd" }, { "clk", c_clk, "clk" },
    { "page", c_page, "page now|browse|eq|sys" }, { "shot", c_shot, "shot" }, { "bench", c_bench, "bench file [n]" },
    { "tone", c_tone, "tone f [ms]" }, { "peek", c_peek, "peek addr [n]" }, { "poke", c_poke, "poke addr value" },
    { "events", c_events, "events on|off" }, { "baud", c_baud, "baud n" }, { "reset", c_reset, "reset" },
};
#define NCMD (int)(sizeof cmds / sizeof cmds[0])

static int c_help(int argc, char **argv)
{
    for (int i = 0; i < NCMD; i++)
        if (argc < 2) printf("%s%s", cmds[i].name, i == NCMD - 1 ? "\n" : " ");
        else if (!strcmp(argv[1], cmds[i].name)) { printf("%s\n", cmds[i].usage); return 0; }
    return argc < 2 ? 0 : 2;
}

static void execute(char *s)
{
    char *argv[8];
    int argc = split(s, argv, 8);
    if (argc == 0) return;
    int e = 2;
    shell_busy = 1;
    if (argc < 0) e = 1;
    else for (int i = 0; i < NCMD; i++) if (!strcmp(argv[0], cmds[i].name)) { e = cmds[i].fn(argc, argv); break; }
    if (e) printf("ERR %d %s\n", e, errtxt[e]);
    else printf("OK\n");
    shell_busy = 0;
    shell_flush_events();
    if (new_baud) { uart_set_baud(new_baud); new_baud = 0; }
}

void shell_poll(void)
{
    for (int k = 0; k < 32; k++) {
        int c = uart_getc();
        if (c < 0) return;
        if (c == '\r' || c == '\n') {
            if (llen) { line[llen] = 0; uart_puts("\n"); llen = 0; execute(line); }
        } else if (c == 8 || c == 127) { if (llen) { llen--; uart_puts("\b \b"); } }
        else if (c == 21) { while (llen) { llen--; uart_puts("\b \b"); } }
        else if (c >= 32 && llen < (int)sizeof line - 1) { line[llen++] = c; uart_putc(c); }
    }
}
