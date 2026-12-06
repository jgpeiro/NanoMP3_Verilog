/* NanoMP3 firmware: initialisation and the cooperative main loop. */
#include "app.h"
#include "lib.h"
#include "player.h"
#include "playlist.h"
#include "gui.h"
#include "hal/hw.h"
#include "hal/uart.h"
#include "hal/gpio.h"
#include "hal/aud.h"
#include "hal/sd.h"
#include "hal/disp.h"
#include "hal/l3d_regs.h"
#include "ff/ff.h"

app_stats_t app_stats;
int app_events_on;
static FATFS *fs;
static uint32_t busy_cyc;

int app_play(int idx)
{
    char path[192];
    if (idx < 0 || pls_path(idx, path, sizeof path)) return 4;
    if (pl.state == PS_PAUSE) player_stop();
    int e = player_open(path, idx);
    if (e) return e;
    app_event("PLAY %d \"%s\" %u.%u", idx, pls_get(idx)->name, pl.dur_ms / 1000, (pl.dur_ms % 1000) / 100);
    gui_track_changed();
    return 0;
}
int app_next(int manual)
{
    int n = pls_next(pl.idx, manual);
    if (n < 0) return 8;
    return app_play(n);
}
int app_prev(void)
{
    if (player_pos_ms() > 3000 && pl.idx >= 0) return app_play(pl.idx);
    int n = pls_prev(pl.idx);
    return n < 0 ? 8 : app_play(n);
}
void app_toggle_pause(void)
{
    if (pl.state == PS_PAUSE) { player_pause(0); app_event("RESUME"); }
    else if (pl.state == PS_PLAY || pl.state == PS_PRIME) { player_pause(1); app_event("PAUSE"); }
    else if (pl.state == PS_IDLE) app_next(1);
}
void app_stats_reset(void)
{
    pl.total_fed = 0; pl.resyncs = 0; pl.errors = 0;
    pl.fe.errors = 0; pl.fe.skipped = 0;
    REG(AUD_UNDERRUN) = 0;
    sd_info.reads = 0; sd_info.errors = 0;
}
/* called by the player when the last frame of a file has been fed */
void app_track_end(int idx)
{
    app_event("END %d", idx);
    if (idx < 0) return;
    int n = pls_next(idx, 0);
    if (n >= 0) app_play(n);
    else gui_track_changed();
}

static void stats_tick(void)
{
    static uint32_t t0, c0;
    uint32_t now = ms_now();
    if (now - t0 < 1000) return;
    uint32_t c = cycles(), dt = c - c0;
    uint32_t spe = REG(L3D_BASE + L3D_CYC_SPE), syn = REG(L3D_BASE + L3D_CYC_SYN);
    REG(L3D_BASE + L3D_CYC_SPE) = 0; REG(L3D_BASE + L3D_CYC_SYN) = 0;
    if (dt) {
        app_stats.spe_pm = muldiv(spe, 1000, dt);
        app_stats.syn_pm = muldiv(syn, 1000, dt);
        app_stats.l3d_pm = app_stats.spe_pm > app_stats.syn_pm ? app_stats.spe_pm : app_stats.syn_pm;
        app_stats.cpu_pm = muldiv(busy_cyc, 1000, dt);
    }
    busy_cyc = 0;
    t0 = now; c0 = c;
    /* warnings, at most one per second */
    static uint32_t last_urun, last_err;
    uint32_t u = REG(AUD_UNDERRUN), e = pl.fe.errors + pl.errors;
    if (pl.state == PS_PLAY && u != last_urun) app_event("WARN underrun %u", u);
    else if (e != last_err) app_event("WARN decode errors %u", e);
    last_urun = u; last_err = e;
}

static void led_heartbeat(void)
{
    uint32_t t = ms_now();
    uint32_t m = ((t >> 9) & 1);                                   /* LED1: alive */
    if (pl.state == PS_PLAY) m |= 4;                               /* LED3: playing */
    if (pl.state == PS_PAUSE && ((t >> 8) & 1)) m |= 4;
    gpio_led(m);
}

/* keeps the decoder fed while a long answer waits for the UART (the player is not re-entrant) */
static int background(void)
{
    static int inside;
    if (inside) return 0;
    inside = 1;
    int work = player_poll();
    inside = 0;
    return work;
}
static void idle_hook(void) { background(); }

int main(void)
{
    uart_idle_hook = idle_hook;
    uart_puts("\nNanoMP3 1.0 booting\n");
    aud_init();
    player_init();
    gui_init();
    fs = sdram_alloc(sizeof(FATFS));
    int mounted = f_mount(fs, "", 1) == FR_OK;
    if (mounted) {
        DIR d;
        if (f_opendir(&d, "/MUSIC") == FR_OK) { f_closedir(&d); pls_scan("/MUSIC"); }
        else pls_scan("/");
    }
    gui_page(PG_NOW);
    printf("NanoMP3 1.0 (" __DATE__ ") PicoRV32 @ %u MHz, L3D %x, SD: %s %u MB %s\n", CLK_HZ / 1000000,
           REG(L3D_BASE + L3D_ID), sd_info.present ? (sd_info.sdhc ? "SDHC" : "SDSC") : "none",
           sd_info.sectors >> 11, mounted ? (fs->fs_type == FS_FAT32 ? "FAT32" : fs->fs_type == FS_FAT16 ? "FAT16" : "FAT12") : "no FAT");
    printf("%s: %d entries\n", pls.cwd, pls.count);

    uint32_t last_frame = disp_frame_count();
    for (;;) {
        uint32_t c0 = cycles();
        int work = background();
        uint32_t ev = gpio_events();
        int enc = gpio_encoder();
        if (ev || enc) { gui_input(ev, enc); work = 1; }
        shell_poll();
        uint32_t f = disp_frame_count();
        if (f != last_frame) { last_frame = f; gui_frame(); work = 1; }
        led_heartbeat();
        stats_tick();
        if (work) busy_cyc += cycles() - c0;
    }
}
