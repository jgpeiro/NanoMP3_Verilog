/* Native MP3 decoder: the firmware's front end (fw/mp3/mp3fe.c) on the PC, driving the
 * bit-accurate L3D model (tools/model). Writes a WAV file and, optionally, the L3D bus trace
 * that the RTL bench (tb/l3d) replays.
 *
 *   mp3dec in.mp3 out.wav [-t trace.txt] [-n frames] [-d dump.txt]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../model/l3model.h"
#include "../../fw/mp3/mp3fe.h"
#include "../../fw/mp3/mp3file.h"
#include "../../fw/hal/l3d_hal.h"
#include "../../fw/hal/l3d_regs.h"

static l3m_t M;
static FILE *trace, *dump;
static int16_t *pcm;
static size_t npcm, cap;

void l3d_wr(uint32_t off, uint32_t v)
{
    if (trace) fprintf(trace, "w %x %x\n", off, v);
    l3m_write(&M, off, v);
}

void l3d_wr8(uint32_t off, uint8_t v)
{
    if (trace) fprintf(trace, "b %x %x\n", off, v);
    uint32_t w = l3m_read(&M, off & ~3u);
    int sh = 8 * (off & 3);
    w = (w & ~(0xffu << sh)) | ((uint32_t)v << sh);
    l3m_write(&M, off & ~3u, w);
}

uint32_t l3d_rd(uint32_t off)
{
    uint32_t v = l3m_read(&M, off);
    if (trace) fprintf(trace, "r %x %x\n", off, v);
    return v;
}

void l3d_wait_spe_idle(void)
{
    if (trace) fprintf(trace, "s\n");
}

static void on_pcm(void *ctx, int16_t l, int16_t r)
{
    (void)ctx;
    if (npcm + 2 > cap) { cap = cap ? 2 * cap : 1 << 16; pcm = realloc(pcm, cap * sizeof *pcm); }
    pcm[npcm++] = l;
    pcm[npcm++] = r;
}

static void on_stage(void *ctx, const char *st, int buf, int ch, const int32_t *x)
{
    (void)ctx;
    if (!dump) return;
    fprintf(dump, "%s %d %d", st, buf, ch);
    for (int i = 0; i < 576; i++) fprintf(dump, " %d", x[i]);
    fprintf(dump, "\n");
}

static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: mp3dec in.mp3 out.wav [-t trace] [-n frames] [-d dump]\n"); return 1; }
    long maxframes = -1;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc) trace = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) maxframes = atol(argv[++i]);
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) dump = fopen(argv[++i], "w");
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n + 8);
    if (fread(buf, 1, n, f) != (size_t)n) return 1;
    memset(buf + n, 0, 8);
    fclose(f);

    l3m_init(&M, on_pcm, on_stage, NULL);
    static mp3fe_t fe;
    mp3fe_init(&fe);
    uint32_t hz = 0;
    long pos = mp3_skip_id3(buf, n), frames = 0;
    int first = 1;
    while (maxframes < 0 || frames < maxframes) {
        mp3_hdr_t h;
        long p = mp3_find_frame(buf, n, pos, &h);
        if (p < 0) break;
        if (first && mp3_is_info_frame(buf + p, &h)) { first = 0; pos = p + h.bytes; continue; }
        first = 0;
        if (!hz) hz = h.hz;
        mp3fe_frame(&fe, buf + p, &h);
        pos = p + h.bytes;
        frames++;
    }
    if (trace) fclose(trace);
    if (dump) fclose(dump);

    FILE *o = fopen(argv[2], "wb");
    fwrite("RIFF", 1, 4, o); put32(o, 36 + npcm * 2); fwrite("WAVEfmt ", 1, 8, o);
    put32(o, 16); put16(o, 1); put16(o, 2); put32(o, hz); put32(o, hz * 4); put16(o, 4); put16(o, 16);
    fwrite("data", 1, 4, o); put32(o, npcm * 2);
    fwrite(pcm, 2, npcm, o);
    fclose(o);
    fprintf(stderr, "%ld frames, %zu samples, %u Hz, errors %u, skipped %u, sat %u\n",
            frames, npcm / 2, hz, fe.errors, fe.skipped, M.satcnt);
    return 0;
}
