/* MP3 front end: see mp3fe.h and the design document, chapter 13 ("Feeding the decoder").
 * Table values are those of ISO/IEC 11172-3 and 13818-3. */
#include "mp3fe.h"
#include "../hal/l3d_hal.h"
#include "../hal/l3d_regs.h"

/* ------------------------------------------------------------------ tables */
static const uint16_t BITRATE[2][15] = {
    { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },   /* MPEG-1 Layer III */
    { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },       /* MPEG-2/2.5 Layer III */
};
static const uint32_t SRATE[9] = { 44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000 };

/* band widths in Huffman order, per sample-rate table (index from TAB_OF_SRI):
 * 0: 11.025/12 kHz, 1: 8 kHz, 2: 22.05 kHz, 3: 24 kHz, 4: 16 kHz, 5: 44.1 kHz, 6: 48 kHz, 7: 32 kHz */
static const uint8_t TAB_OF_SRI[9] = { 5, 6, 7, 2, 3, 4, 0, 0, 1 };
static const uint8_t W_LONG[8][23] = {
    { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
    { 12,12,12,12,12,12,16,20,24,28,32,40,48,56,64,76,90,2,2,2,2,2,0 },
    { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
    { 6,6,6,6,6,6,8,10,12,14,16,18,22,26,32,38,46,54,62,70,76,36,0 },
    { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
    { 4,4,4,4,4,4,6,6,8,8,10,12,16,20,24,28,34,42,50,54,76,158,0 },
    { 4,4,4,4,4,4,6,6,6,8,10,12,16,18,22,28,34,40,46,54,54,192,0 },
    { 4,4,4,4,4,4,6,6,8,10,12,16,20,24,30,38,46,56,68,84,102,26,0 }
};
static const uint8_t W_SHORT[8][40] = {
    { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
    { 8,8,8,8,8,8,8,8,8,12,12,12,16,16,16,20,20,20,24,24,24,28,28,28,36,36,36,2,2,2,2,2,2,2,2,2,26,26,26,0 },
    { 4,4,4,4,4,4,4,4,4,6,6,6,6,6,6,8,8,8,10,10,10,14,14,14,18,18,18,26,26,26,32,32,32,42,42,42,18,18,18,0 },
    { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,32,32,32,44,44,44,12,12,12,0 },
    { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
    { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,22,22,22,30,30,30,56,56,56,0 },
    { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,6,6,6,10,10,10,12,12,12,14,14,14,16,16,16,20,20,20,26,26,26,66,66,66,0 },
    { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,12,12,12,16,16,16,20,20,20,26,26,26,34,34,34,42,42,42,12,12,12,0 }
};
static const uint8_t W_MIXED[8][40] = {
    { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
    { 12,12,12,4,4,4,8,8,8,12,12,12,16,16,16,20,20,20,24,24,24,28,28,28,36,36,36,2,2,2,2,2,2,2,2,2,26,26,26,0 },
    { 6,6,6,6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,14,14,14,18,18,18,26,26,26,32,32,32,42,42,42,18,18,18,0 },
    { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,32,32,32,44,44,44,12,12,12,0 },
    { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
    { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,22,22,22,30,30,30,56,56,56,0 },
    { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,6,6,6,10,10,10,12,12,12,14,14,14,16,16,16,20,20,20,26,26,26,66,66,66,0 },
    { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,8,8,8,12,12,12,16,16,16,20,20,20,26,26,26,34,34,34,42,42,42,12,12,12,0 }
};
static const uint8_t PRETAB[22] = { 0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,3,2,0 };
static const uint8_t SLEN[2][16] = {
    { 0,0,0,0,3,1,1,1,2,2,2,3,3,3,4,4 }, { 0,1,2,3,0,1,2,3,1,2,3,1,2,3,2,3 } };
/* number of scalefactors per partition for MPEG-2 LSF: [table][long, short, mixed][partition] */
static const uint8_t NR_SFB[6][3][4] = {
    { {6,5,5,5}, {9,9,9,9}, {6,9,9,9} },    { {6,5,7,3}, {9,9,12,6}, {6,9,12,6} },
    { {11,10,0,0}, {18,18,0,0}, {15,18,0,0} }, { {7,7,7,0}, {12,12,12,0}, {6,15,12,0} },
    { {6,6,6,3}, {12,9,9,6}, {6,12,9,6} },  { {8,8,5,0}, {15,12,9,0}, {6,18,9,0} } };
static const int32_t PAN_L[7] = { 0, 13849, 23988, 32768, 41548, 51687, 65536 };
static const int32_t PAN_R[7] = { 65536, 51687, 41548, 32768, 23988, 13849, 0 };
static const uint16_t IO4[33] = { 65535, 55109, 46341, 38968, 32768, 27554, 23170, 19484, 16384, 13777, 11585, 9742,
    8192, 6889, 5793, 4871, 4096, 3444, 2896, 2435, 2048, 1722, 1448, 1218, 1024, 861, 724, 609, 512, 431, 362, 304, 256 };
static const uint16_t IO2[33] = { 65535, 46341, 32768, 23170, 16384, 11585, 8192, 5793, 4096, 2896, 2048, 1448,
    1024, 724, 512, 362, 256, 181, 128, 91, 64, 45, 32, 23, 16, 11, 8, 6, 4, 3, 2, 1, 1 };
/* spectrum analyzer bin edges (Hz), 40 Hz .. 16 kHz logarithmic; EQ band edges (Hz) */
static const uint16_t BIN_EDGE[33] = { 40, 48, 58, 70, 85, 102, 123, 148, 179, 216, 260, 314, 378, 456, 550, 663, 800,
    965, 1163, 1403, 1692, 2040, 2460, 2967, 3578, 4314, 5203, 6274, 7566, 9124, 11002, 13268, 16000 };
static const uint16_t EQ_EDGE[9] = { 44, 89, 177, 354, 707, 1414, 2828, 5657, 11314 };

/* ------------------------------------------------------------------ header */
int mp3_parse_header(const uint8_t *h, mp3_hdr_t *r)
{
    if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0) return 0;
    int id = (h[1] >> 3) & 3, layer = (h[1] >> 1) & 3;
    int bri = h[2] >> 4, sfi = (h[2] >> 2) & 3;
    if (id == 1 || layer != 1 || bri == 0 || bri == 15 || sfi == 3) return 0;
    r->ver = id == 3 ? 1 : (id == 2 ? 2 : 25);
    r->crc = !(h[1] & 1);
    r->pad = (h[2] >> 1) & 1;
    r->mode = h[3] >> 6;
    r->modext = (h[3] >> 4) & 3;
    r->nch = r->mode == 3 ? 1 : 2;
    r->granules = r->ver == 1 ? 2 : 1;
    r->sri = (r->ver == 1 ? 0 : (r->ver == 2 ? 3 : 6)) + sfi;
    r->hz = SRATE[r->sri];
    r->kbps = BITRATE[r->ver != 1][bri];
    r->bytes = (uint16_t)((r->ver == 1 ? 144000u : 72000u) * r->kbps / r->hz + r->pad);
    if (r->ver == 1) r->side = r->nch == 1 ? 17 : 32;
    else r->side = r->nch == 1 ? 9 : 17;
    return r->bytes;
}

/* ------------------------------------------------------------------ bit reader over a byte array */
typedef struct { const uint8_t *p; uint32_t pos; } bits_t;

static uint32_t gb(bits_t *b, int n)
{
    uint32_t v = 0;
    while (n--) {
        v = (v << 1) | ((b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1);
        b->pos++;
    }
    return v;
}

static int side_info(const uint8_t *p, const mp3_hdr_t *h, int *mdb, uint8_t scfsi[2], mp3_gch_t g[2][2])
{
    bits_t b = { p, 0 };
    if (h->ver == 1) {
        *mdb = gb(&b, 9);
        gb(&b, h->nch == 1 ? 5 : 3);
        for (int ch = 0; ch < h->nch; ch++) scfsi[ch] = gb(&b, 4);
    } else {
        *mdb = gb(&b, 8);
        gb(&b, h->nch == 1 ? 1 : 2);
        scfsi[0] = scfsi[1] = 0;
    }
    for (int gr = 0; gr < h->granules; gr++)
        for (int ch = 0; ch < h->nch; ch++) {
            mp3_gch_t *s = &g[gr][ch];
            s->part23 = gb(&b, 12);
            s->bv = gb(&b, 9);
            s->gg = gb(&b, 8);
            s->sfc = gb(&b, h->ver == 1 ? 4 : 9);
            s->ws = gb(&b, 1);
            if (s->ws) {
                s->bt = gb(&b, 2);
                s->mix = gb(&b, 1);
                s->tsel[0] = gb(&b, 5); s->tsel[1] = gb(&b, 5); s->tsel[2] = 0;
                for (int w = 0; w < 3; w++) s->sbg[w] = gb(&b, 3);
                if (s->bt == 0) return -1;
                s->r0 = (s->bt == 2 && !s->mix) ? 8 : 7;
                s->r1 = 36;          /* region 1 extends to the end of the big values */
            } else {
                s->bt = 0; s->mix = 0;
                for (int t = 0; t < 3; t++) s->tsel[t] = gb(&b, 5);
                s->r0 = gb(&b, 4);
                s->r1 = gb(&b, 3);
                s->sbg[0] = s->sbg[1] = s->sbg[2] = 0;
            }
            s->pre = h->ver == 1 ? gb(&b, 1) : (s->sfc >= 500);
            s->sfs = gb(&b, 1);
            s->c1t = gb(&b, 1);
            if (s->bv > 288) return -1;
            if (s->bt != 2) s->mix = 0;
        }
    return 0;
}

/* ------------------------------------------------------------------ scalefactor bit reader
 * Reads the main data back from the L3D reservoir (stream byte k at RES + k, little-endian words),
 * one 32-bit word at a time: a few words per granule and channel. */
static uint32_t bs_pos, bs_word;
static int bs_cw = -1;
static void bsseek(uint32_t bitpos) { bs_pos = bitpos & (L3D_RES_BITS - 1); bs_cw = -1; }
static uint32_t bsget(int n)
{
    uint32_t v = 0;
    while (n > 0) {
        int w = (bs_pos >> 5) & (L3D_RES_BYTES / 4 - 1);
        if (w != bs_cw) {
            uint32_t r = l3d_rd(L3D_RES + 4 * w);
            bs_word = (r << 24) | ((r & 0xff00) << 8) | ((r >> 8) & 0xff00) | (r >> 24);
            bs_cw = w;
        }
        int o = bs_pos & 31, k = 32 - o < n ? 32 - o : n;
        v = (v << k) | ((bs_word << o) >> (32 - k));
        bs_pos = (bs_pos + k) & (L3D_RES_BITS - 1);
        n -= k;
    }
    return v;
}

/* band list in Huffman order for one granule/channel */
typedef struct { uint8_t n, nlong; const uint8_t *w; } bands_t;

static void band_list(const mp3_gch_t *s, int sri, bands_t *bl)
{
    int t = TAB_OF_SRI[sri];
    if (s->bt != 2) { bl->w = W_LONG[t]; bl->nlong = 22; }
    else if (!s->mix) { bl->w = W_SHORT[t]; bl->nlong = 0; }
    else { bl->w = W_MIXED[t]; bl->nlong = sri < 3 ? 8 : 6; }
    int n = 0;
    while (bl->w[n]) n++;
    bl->n = n;
}

/* read the scalefactors of one granule/channel into sf[] (band order); returns bits read.
 * isill[] (LSF intensity stereo only) gets the illegal intensity position per band. */
static int scalefactors(mp3fe_t *fe, const mp3_hdr_t *h, const mp3_gch_t *s, const bands_t *bl,
                        int gr, int ch, int scfsi, uint8_t *sf, uint8_t *ismax)
{
    int bits = 0, i = 0;
    for (int k = 0; k < 40; k++) { sf[k] = 0; ismax[k] = 0xff; }
    if (h->ver == 1) {
        int s1 = SLEN[0][s->sfc], s2 = SLEN[1][s->sfc];
        if (s->bt == 2) {
            int n1 = bl->nlong ? 17 : 18;           /* mixed: 8 long + 9 short use slen1 */
            for (; i < n1; i++) { sf[i] = bsget(s1); bits += s1; }
            for (; i < n1 + 18; i++) { sf[i] = bsget(s2); bits += s2; }
        } else {
            static const uint8_t grp[5] = { 0, 6, 11, 16, 21 };
            for (int g = 0; g < 4; g++) {
                int sl = g < 2 ? s1 : s2;
                for (i = grp[g]; i < grp[g + 1]; i++) {
                    if (gr == 1 && (scfsi & (8 >> g))) sf[i] = fe->sf_prev[ch][i];
                    else { sf[i] = bsget(sl); bits += sl; }
                }
            }
        }
        if (gr == 0) for (int k = 0; k < 40; k++) fe->sf_prev[ch][k] = sf[k];
    } else {
        int slen[4], tab, ist = (h->modext & 1) && ch == 1;
        int sc = s->sfc;
        if (!ist) {
            if (sc < 400) { slen[0] = (sc >> 4) / 5; slen[1] = (sc >> 4) % 5; slen[2] = (sc & 15) >> 2; slen[3] = sc & 3; tab = 0; }
            else if (sc < 500) { sc -= 400; slen[0] = (sc >> 2) / 5; slen[1] = (sc >> 2) % 5; slen[2] = sc & 3; slen[3] = 0; tab = 1; }
            else { sc -= 500; slen[0] = sc / 3; slen[1] = sc % 3; slen[2] = slen[3] = 0; tab = 2; }
        } else {
            sc >>= 1;
            if (sc < 180) { slen[0] = sc / 36; slen[1] = (sc % 36) / 6; slen[2] = sc % 6; slen[3] = 0; tab = 3; }
            else if (sc < 244) { sc -= 180; slen[0] = (sc % 64) >> 4; slen[1] = (sc % 16) >> 2; slen[2] = sc % 4; slen[3] = 0; tab = 4; }
            else { sc -= 244; slen[0] = sc / 3; slen[1] = sc % 3; slen[2] = slen[3] = 0; tab = 5; }
        }
        int bk = s->bt != 2 ? 0 : (s->mix ? 2 : 1);
        for (int p = 0; p < 4; p++)
            for (int k = 0; k < NR_SFB[tab][bk][p] && i < 40; k++, i++) {
                sf[i] = bsget(slen[p]);
                bits += slen[p];
                ismax[i] = (uint8_t)((1 << slen[p]) - 1);
            }
    }
    return bits;
}

static int freq_bin(uint32_t f, const uint16_t *edge, int n)
{
    int b = 0;
    while (b < n && f >= edge[b]) b++;
    return b;
}

/* gain table: q per band, the spectrum bin and window; returns number of entries */
static int gains(mp3fe_t *fe, const mp3_hdr_t *h, const mp3_gch_t *s, const bands_t *bl, const uint8_t *sf,
                 int slot)
{
    int mult = s->sfs ? 4 : 2, L = 0, f = 0;
    for (int i = 0; i < bl->n; i++) {
        int w = bl->w[i], q, win;
        uint32_t hz;
        if (i < bl->nlong || s->bt != 2) {
            int pre = (s->pre && s->bt != 2 && i < 22) ? PRETAB[i] : 0;
            q = s->gg - 210 - mult * (sf[i] + pre);
            win = 3;
            hz = (uint32_t)(L + w / 2) * h->hz / 1152;
        } else {
            int wn = (i - bl->nlong) % 3;
            q = s->gg - 210 - 8 * s->sbg[wn] - mult * sf[i];
            win = wn;
            if (wn == 0) f = L / 3;
            hz = (uint32_t)(f + w / 2) * h->hz / 384;
        }
        int eqb = freq_bin(hz, EQ_EDGE, 9);
        q += fe->eq[eqb];
        if (q < -512) q = -512;
        if (q > 511) q = 511;
        int bin = freq_bin(hz, BIN_EDGE, 33);
        bin = bin > 0 ? bin - 1 : 0;
        if (bin > 31) bin = 31;
        L += w;
        l3d_wr(L3D_DESC(slot) + 4 * (L3D_GAIN_W + i), L3D_GAIN(L, q, win, bin));
    }
    return bl->n;
}

static int region_line(const bands_t *bl, int nb)
{
    int L = 0;
    for (int i = 0; i < nb && i < bl->n; i++) L += bl->w[i];
    return L > 576 ? 576 : L;
}

/* intensity stereo table, minimp3-equivalent rules (ISO 11172-3 2.4.3.4.9.3, 13818-3) */
static void stereo_table(const mp3_hdr_t *h, const mp3_gch_t *s1, const bands_t *bl, const uint8_t *ispos,
                         const uint8_t *ismax)
{
    int max_band[3] = { -1, -1, -1 };
    uint32_t nz[4];
    for (int w = 0; w < 4; w++) nz[w] = l3d_rd(L3D_NZ_END(1, w));
    /* band index of the last non-zero line, per window */
    int L = 0;
    for (int i = 0; i < bl->n; i++) {
        int win = (i < bl->nlong || s1->bt != 2) ? 3 : (i - bl->nlong) % 3;
        if (nz[win] > (uint32_t)L) max_band[i % 3] = i;
        L += bl->w[i];
    }
    if (bl->nlong || s1->bt != 2) {
        int m = max_band[0] > max_band[1] ? max_band[0] : max_band[1];
        if (max_band[2] > m) m = max_band[2];
        max_band[0] = max_band[1] = max_band[2] = m;
    }
    uint8_t pos[40];
    for (int i = 0; i < 40; i++) pos[i] = (h->ver != 1 && ispos[i] == ismax[i]) ? 0xff : ispos[i];
    int blocks = (s1->bt == 2) ? 3 : 1;
    for (int i = 0; i < blocks; i++) {
        int itop = bl->n - blocks + i, prev = itop - blocks;
        pos[itop] = max_band[i] >= prev ? (h->ver == 1 ? 3 : 0) : pos[prev];
    }
    int ms = (h->modext & 2) ? 1 : 0, maxpos = h->ver == 1 ? 7 : 64, sh = s1->sfc & 1;
    L = 0;
    for (int i = 0; i < bl->n; i++) {
        int win = (i < bl->nlong || s1->bt != 2) ? 3 : (i - bl->nlong) % 3;
        int mode = ms ? L3D_ST_MS : L3D_ST_LR;
        int32_t kl = 0, kr = 0;
        if (i > max_band[i % 3] && pos[i] < maxpos) {
            mode = L3D_ST_IS;
            if (h->ver == 1) { kl = PAN_L[pos[i]]; kr = PAN_R[pos[i]]; }
            else {
                int n = (pos[i] + 1) >> 1;
                int32_t k = (n > 32) ? 0 : (sh ? IO2[n] : IO4[n]);
                if (n == 0) k = 65536;
                if (pos[i] & 1) { kl = k; kr = 65536; } else { kl = 65536; kr = k; }
            }
        }
        L += bl->w[i];
        l3d_wr(L3D_STEREO + 8 * i, L3D_STE0(L, mode, win, kl));
        l3d_wr(L3D_STEREO + 8 * i + 4, L3D_STE1(kr));
    }
}

/* ------------------------------------------------------------------ reservoir */
static void res_copy(mp3fe_t *fe, const uint8_t *p, int n)
{
    uint32_t a = fe->wptr & (L3D_RES_BYTES - 1);
    int i = 0;
    while (i < n && (a & 3)) { l3d_wr8(L3D_RES + a, p[i++]); a = (a + 1) & (L3D_RES_BYTES - 1); }
    while (n - i >= 4) {
        l3d_wr(L3D_RES + a, (uint32_t)p[i] | ((uint32_t)p[i + 1] << 8) | ((uint32_t)p[i + 2] << 16) | ((uint32_t)p[i + 3] << 24));
        i += 4; a = (a + 4) & (L3D_RES_BYTES - 1);
    }
    while (i < n) { l3d_wr8(L3D_RES + a, p[i++]); a = (a + 1) & (L3D_RES_BYTES - 1); }
    fe->wptr += n;
    l3d_wr(L3D_RES_WPTR, fe->wptr & 0x1fff);
}

void mp3fe_init(mp3fe_t *fe)
{
    for (unsigned i = 0; i < sizeof *fe; i++) ((uint8_t *)fe)[i] = 0;
    fe->last_sri = -1;
    l3d_wr(L3D_CTRL, 1 | 4);          /* reset, AUTO_SYN */
}

void mp3fe_reset(mp3fe_t *fe)
{
    fe->valid = 0;
    l3d_wait_spe_idle();
    l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_FLUSH, 0, 0, 0));
}

/* ------------------------------------------------------------------ one frame */
int mp3fe_frame(mp3fe_t *fe, const uint8_t *frame, const mp3_hdr_t *h)
{
    int mdb;
    uint8_t scfsi[2];
    mp3_gch_t g[2][2];
    int off = 4 + (h->crc ? 2 : 0);
    if (side_info(frame + off, h, &mdb, scfsi, g) < 0) { fe->errors++; return -1; }
    int nmain = h->bytes - off - h->side;
    if (nmain < 0) { fe->errors++; return -1; }

    l3d_wait_spe_idle();                 /* one frame in flight: reservoir and slots are free */
    uint32_t main_start = fe->wptr - mdb;
    int usable = (uint32_t)mdb <= fe->valid;
    res_copy(fe, frame + off + h->side, nmain);
    fe->valid += nmain;
    if (fe->valid > L3D_RES_BYTES - 1536) fe->valid = L3D_RES_BYTES - 1536;
    fe->frames++;

    uint32_t bitpos = main_start * 8;
    for (int gr = 0; gr < h->granules; gr++) {
        uint8_t ispos[40], ismax[40];
        bands_t bl1 = { 0, 0, 0 };
        const mp3_gch_t *s1 = &g[gr][h->nch - 1];
        if (!usable) {
            for (int ch = 0; ch < h->nch; ch++) {
                l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_ZERO, 0, ch, 0));
                bitpos += g[gr][ch].part23;
            }
            l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_COMMIT, h->nch == 1, 0, 0));
            continue;
        }
        for (int ch = 0; ch < h->nch; ch++) {
            const mp3_gch_t *s = &g[gr][ch];
            int slot = gr * h->nch + ch;
            uint8_t sf[40], ismx[40];
            bands_t bl;
            band_list(s, h->sri, &bl);
            bsseek(bitpos);
            int p2 = scalefactors(fe, h, s, &bl, gr, ch, scfsi[ch], sf, ismx);
            if (p2 > s->part23) { p2 = s->part23; fe->errors++; }
            int nb = gains(fe, h, s, &bl, sf, slot);
            int reg1 = region_line(&bl, s->r0 + 1);
            int reg2 = s->ws ? 576 : region_line(&bl, s->r0 + 1 + s->r1 + 1);
            l3d_wr(L3D_DESC(slot) + 0, L3D_D0(s->ws ? s->bt : 0, s->mix, s->c1t, s->tsel[0], s->tsel[1], s->tsel[2], ch, s->bv));
            l3d_wr(L3D_DESC(slot) + 4, L3D_D1(reg1, reg2));
            l3d_wr(L3D_DESC(slot) + 8, L3D_D2(bitpos + p2, bitpos + s->part23));
            l3d_wr(L3D_DESC(slot) + 12, L3D_D3(nb));
            l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_HUFF, 0, 0, slot));
            if (ch == 1) { for (int k = 0; k < 40; k++) { ispos[k] = sf[k]; ismax[k] = ismx[k]; } bl1 = bl; }
            bitpos += s->part23;
        }
        if (h->nch == 2 && h->mode == 1) {
            if (h->modext & 1) {
                l3d_wait_spe_idle();
                stereo_table(h, s1, &bl1, ispos, ismax);
                l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_STEREO, ((h->modext & 2) ? 1 : 0) | 2, 0, 0));
            } else if (h->modext & 2) {
                l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_STEREO, 1, 0, 0));
            }
        }
        for (int ch = 0; ch < h->nch; ch++) {
            const mp3_gch_t *s = &g[gr][ch];
            if (s->bt != 2) l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_ALIAS, 31, ch, 0));
            else if (s->mix) l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_ALIAS, 1, ch, 0));
        }
        l3d_wr(L3D_CMD, L3D_CMDW(L3D_OP_COMMIT, h->nch == 1, 0, 0));
    }
    if (!usable) fe->skipped++;
    return 0;
}
