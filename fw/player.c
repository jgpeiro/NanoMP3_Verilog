#include "player.h"
#include "lib.h"
#include "hal/hw.h"
#include "hal/aud.h"
#include "hal/l3d_regs.h"
#include "hal/l3d_hal.h"
#include "mp3/mp3file.h"
#include "ff/ff.h"

player_t pl;

#define RSZ      FILEBUF_SIZE
#define RMASK    (RSZ - 1)
#define CHUNK    4096u
#define FRAMEBUF ((uint8_t *)(uintptr_t)(FILEBUF + RSZ))   /* 2 KB linear frame copy */

static FIL fil;
static uint8_t *const ring = (uint8_t *)(uintptr_t)FILEBUF;
static uint32_t rd, wr;          /* absolute file offsets: parse position, end of data in the ring */
static uint8_t eof, file_open, insync;

/* ------------------------------------------------------------------ read-ahead ring */
static int fill_chunk(void)
{
    if (!file_open || eof || RSZ - (wr - rd) < CHUNK) return 0;
    UINT br = 0;
    if (f_read(&fil, ring + (wr & RMASK), CHUNK, &br) != FR_OK) { eof = 1; pl.errors++; return 1; }
    wr += br;
    if (br < CHUNK) eof = 1;
    return 1;
}
static int ensure(uint32_t n)        /* make n bytes available at rd if possible (blocking) */
{
    while (wr - rd < n && !eof) if (!fill_chunk()) break;
    return wr - rd >= n;
}
static void ring_copy(uint8_t *dst, uint32_t off, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) dst[i] = ring[(off + i) & RMASK];
}
static void seek_abs(uint32_t off)
{
    if (off >= rd && off <= wr) { rd = off; return; }
    uint32_t base = off & ~(CHUNK - 1);
    f_lseek(&fil, base);
    rd = wr = base;
    eof = 0;
    ensure(off - base + 1);
    rd = off;
}

/* ------------------------------------------------------------------ frame sync */
static int hdr_at(uint32_t off, mp3_hdr_t *h)
{
    uint8_t b[4];
    ring_copy(b, off, 4);
    if (b[0] != 0xFF || (b[1] & 0xE0) != 0xE0) return 0;
    return mp3_parse_header(b, h);
}
/* next frame at rd: 1 found (h, length in h->bytes), 0 need more data, -1 end of stream */
static int next_frame(mp3_hdr_t *h)
{
    for (int budget = 0; budget < 8192; budget++) {
        uint32_t av = wr - rd;
        if (av < 4) return eof ? -1 : 0;
        int len = hdr_at(rd, h);
        if (len && h->sri == pl.hdr.sri && h->ver == pl.hdr.ver) {
            if (av < (uint32_t)len + (insync ? 0 : 4)) {
                if (!eof) return 0;
                if (av < (uint32_t)len) return -1;
            }
            if (insync || av < (uint32_t)len + 4) { insync = 1; return 1; }
            mp3_hdr_t h2;
            if (hdr_at(rd + len, &h2) && h2.sri == h->sri) { insync = 1; return 1; }
        }
        if (insync) { insync = 0; pl.resyncs++; }
        rd++;
    }
    return 0;
}

/* ------------------------------------------------------------------ open */
static void lame_info(const uint8_t *f, const mp3_hdr_t *h)
{
    const uint8_t *p = f + 4 + (h->crc ? 2 : 0) + h->side;
    if (!((p[0] == 'X' && p[1] == 'i') || (p[0] == 'I' && p[1] == 'n'))) return;
    uint32_t flags = p[7];
    const uint8_t *q = p + 8;
    if (flags & 1) q += 4;
    if (flags & 2) q += 4;
    if (flags & 4) { memcpy(pl.toc, q, 100); pl.has_toc = 1; q += 100; }
    pl.vbr = p[0] == 'X';
}

/* L3D reset (drops everything in flight), keeping the equalizer and the bins setting */
static void hard_reset(void)
{
    int8_t eq[10]; memcpy(eq, pl.fe.eq, sizeof eq);
    uint8_t bins = pl.fe.bins_on;
    mp3fe_init(&pl.fe);
    memcpy(pl.fe.eq, eq, sizeof eq);
    pl.fe.bins_on = bins;
}

void player_init(void)
{
    memset(&pl, 0, sizeof pl);
    pl.idx = -1;
    mp3fe_init(&pl.fe);
}

static void close_file(void) { if (file_open) f_close(&fil); file_open = 0; }

int player_open(const char *path, int idx)
{
    close_file();
    if (f_open(&fil, path, FA_READ) != FR_OK) { pl.state = PS_IDLE; return 4; }
    file_open = 1;
    rd = wr = 0; eof = 0;
    uint32_t old_hz = aud.running ? pl.hdr.hz : 0;
    int old_state = pl.state;
    memset(&pl.tags, 0, sizeof pl.tags);
    pl.fsize = f_size(&fil);
    pl.idx = idx;
    strncpy(pl.name, strrchr(path, '/') ? strrchr(path, '/') + 1 : path, sizeof pl.name);
    pl.has_toc = pl.vbr = 0; pl.total_frames = 0; pl.frames = 0; pl.pos_base_ms = 0; pl.bits = 0;
    pl.resyncs = 0; pl.errors = 0;

    /* ID3v2 */
    ensure(64 * 1024 < pl.fsize ? 64 * 1024 : pl.fsize);
    uint8_t h10[10];
    uint32_t start = 0;
    if (wr >= 10) {
        ring_copy(h10, 0, 10);
        if (h10[0] == 'I' && h10[1] == 'D' && h10[2] == '3') {
            start = mp3_skip_id3(h10, 0x7fffffff);
            uint32_t n = start < wr ? start : wr;
            if (n > 16384) n = 16384;
            uint8_t *tmp = FRAMEBUF + 2048;               /* SDRAM scratch for the tag */
            ring_copy(tmp, 0, n);
            id3_read(tmp, n, &pl.tags);
        }
    }
    if (!pl.tags.title[0] && pl.fsize > 128) {
        uint8_t *t1 = FRAMEBUF + 2048;
        FIL f2; UINT br;
        if (f_open(&f2, path, FA_READ) == FR_OK) {
            if (f_lseek(&f2, pl.fsize - 128) == FR_OK && f_read(&f2, t1, 128, &br) == FR_OK && br == 128)
                id3v1_read(t1, &pl.tags);
            f_close(&f2);
        }
    }
    seek_abs(start);

    /* first frame: accept the first header followed by a matching one */
    mp3_hdr_t h;
    int found = 0;
    for (int tries = 0; tries < 65536 && ensure(8); tries++) {
        int len = hdr_at(rd, &h);
        if (len) {
            mp3_hdr_t h2;
            if (!ensure(len + 4) || (hdr_at(rd + len, &h2) && h2.sri == h.sri && h2.ver == h.ver)) { found = 1; break; }
        }
        rd++;
    }
    if (!found) { close_file(); pl.state = PS_IDLE; return 5; }
    pl.hdr = h;
    ensure(h.bytes);
    ring_copy(FRAMEBUF, rd, h.bytes);
    pl.audio_start = rd;
    if (mp3_is_info_frame(FRAMEBUF, &h)) {
        pl.total_frames = mp3_info_frames(FRAMEBUF, &h);
        lame_info(FRAMEBUF, &h);
        rd += h.bytes;
        pl.audio_start = rd;
        mp3_hdr_t h2;
        if (ensure(4) && hdr_at(rd, &h2)) pl.hdr = h2;       /* describe the stream by an audio frame */
    }
    uint32_t spf = h.granules * 576;
    if (pl.total_frames) pl.dur_ms = muldiv(pl.total_frames * spf, 1000, h.hz);
    else pl.dur_ms = muldiv(pl.fsize - pl.audio_start, 8, h.kbps);

    /* decoder and audio: gapless when the rate is unchanged and the output is running */
    insync = 1;
    if (old_hz == h.hz && (old_state == PS_PLAY || old_state == PS_DRAIN)) {
        mp3fe_reset(&pl.fe);
        pl.state = PS_PLAY;
    } else {
        aud_config(h.hz);
        hard_reset();
        pl.state = PS_PRIME;
    }
    pl.eof_ms = 0;
    return 0;
}

/* ------------------------------------------------------------------ feeding */
static int feed_one(void)
{
    if (!(l3d_rd(L3D_STATUS) & L3D_ST_SPEIDLE)) return 0;
    mp3_hdr_t h;
    int r = next_frame(&h);
    if (r <= 0) return r;
    ring_copy(FRAMEBUF, rd, h.bytes);
    mp3fe_frame(&pl.fe, FRAMEBUF, &h);
    rd += h.bytes;
    pl.frames++;
    pl.total_fed++;
    pl.bits += h.bytes * 8u;
    return 1;
}

int player_poll(void)
{
    int work = fill_chunk();
    switch (pl.state) {
    case PS_PRIME:
    case PS_PLAY: {
        int r = feed_one();
        if (r > 0) work = 1;
        if (pl.state == PS_PRIME && (aud_level() >= 512 || r < 0)) { aud_start(); pl.state = PS_PLAY; }
        if (r < 0) {
            close_file();
            pl.state = PS_DRAIN;
            pl.eof_ms = ms_now();
            app_track_end(pl.idx);            /* may open the next file (gapless) */
        }
        break; }
    case PS_DRAIN:
        if ((l3d_rd(L3D_STATUS) & L3D_ST_IDLE) && aud_level() == 0) {
            aud_stop();
            pl.state = PS_IDLE;
        }
        break;
    default: break;
    }
    return work;
}

void player_pause(int on)
{
    if (on && (pl.state == PS_PLAY || pl.state == PS_PRIME)) { aud_pause(1); pl.state = PS_PAUSE; }
    else if (!on && pl.state == PS_PAUSE) { aud_pause(0); pl.state = PS_PLAY; }
}

void player_stop(void)
{
    close_file();
    aud_stop();
    mp3fe_init(&pl.fe);
    pl.state = PS_IDLE;
}

uint32_t player_pos_ms(void)
{
    if (!pl.hdr.hz) return 0;
    uint32_t spf = pl.hdr.granules * 576;
    uint32_t smp = pl.frames * spf;
    uint32_t lag = aud_level();
    smp = smp > lag ? smp - lag : 0;
    return pl.pos_base_ms + muldiv(smp, 1000, pl.hdr.hz);
}

int player_seek_ms(uint32_t ms)
{
    if (!file_open || pl.state == PS_IDLE || pl.state == PS_DRAIN) return 7;
    if (ms > pl.dur_ms) return 8;
    uint32_t span = pl.fsize - pl.audio_start, off;
    uint32_t pm = pl.dur_ms ? muldiv(ms, 1000, pl.dur_ms) : 0;      /* per mille */
    if (pm > 999) pm = 999;
    if (pl.has_toc) {
        uint32_t i = pm / 10, f = pm % 10;
        uint32_t a = pl.toc[i], b = i < 99 ? pl.toc[i + 1] : 256;
        uint32_t t = a * 10 + (b - a) * f;               /* in 1/2560 of the file */
        off = pl.audio_start + muldiv(span, t, 2560);
    } else off = pl.audio_start + muldiv(span, pm, 1000);
    hard_reset();
    seek_abs(off);
    insync = 0;
    pl.frames = 0;
    pl.pos_base_ms = ms;
    aud_config(pl.hdr.hz);
    REG(AUD_SKIP) = pl.hdr.granules * 576;               /* the first frame lacks its overlap */
    pl.state = PS_PRIME;
    return 0;
}

/* decode as fast as possible with the audio output disconnected */
int player_bench(const char *path, uint32_t n, uint32_t *cyc, uint32_t *done, uint32_t *audio_ms)
{
    player_stop();
    int e = player_open(path, -1);
    if (e) return e;
    aud_source_cpu(1);                    /* L3D's PCM goes nowhere, the FIFO never fills */
    ensure(RSZ / 2);
    uint32_t c0 = cycles(), k = 0;
    while (k < n) {
        if (feed_one() > 0) k++;
        else {
            mp3_hdr_t h;
            if (next_frame(&h) < 0) break;
            fill_chunk();
        }
    }
    while (!(l3d_rd(L3D_STATUS) & L3D_ST_IDLE)) ;
    *cyc = cycles() - c0;
    *done = k;
    *audio_ms = muldiv(k * pl.hdr.granules * 576, 1000, pl.hdr.hz);
    player_stop();
    aud_source_cpu(0);
    return 0;
}
