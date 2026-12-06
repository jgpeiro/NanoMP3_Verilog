/* Bit-accurate functional model of L3D. See l3model.h and the design document, chapters 6 and 7.
 * Every arithmetic step here is the contract for the RTL: same operands, same rounding
 * (round half up on the two's complement value), same saturation. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "l3model.h"
#include "l3tables.h"
#include "../../fw/hal/l3d_regs.h"

#define SAT24 8388607

static int32_t sat24(int64_t v, l3m_t *m)
{
    if (v > SAT24) { if (m) m->satcnt++; return SAT24; }
    if (v < -SAT24) { if (m) m->satcnt++; return -SAT24; }
    return (int32_t)v;
}

static int64_t rr(int64_t v, int n) { return (v + ((int64_t)1 << (n - 1))) >> n; }

static int16_t sat16(int64_t v)
{
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

/* ------------------------------------------------------------------ bit access in the ring */
static uint32_t peek(const l3m_t *m, uint32_t pos, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        uint32_t p = (pos + i) & (L3D_RES_BITS - 1);
        v = (v << 1) | ((m->res[p >> 3] >> (7 - (p & 7))) & 1);
    }
    return v;
}

typedef struct { const l3m_t *m; uint32_t pos; int32_t left; } brd_t;

static uint32_t get(brd_t *b, int n)
{
    uint32_t v = n ? peek(b->m, b->pos, n) : 0;
    b->pos = (b->pos + n) & (L3D_RES_BITS - 1);
    b->left -= n;
    return v;
}

/* walk one Huffman tree: returns the 8-bit payload; *bad set on an invalid table */
static int walk(brd_t *b, int table, int *bad)
{
    uint16_t root = HUFF_ROOT[table];
    if (!(root >> 15)) { *bad = 1; return 0; }
    uint32_t addr = (root >> 2) & 0x1fff;
    int w = (root & 3) + 1;
    for (int step = 0; step < 8; step++) {
        uint16_t e = HUFF_ROM[addr + peek(b->m, b->pos, w)];
        if (e & 0x8000) {
            get(b, (e >> 12) & 7);
            return e & 0xff;
        }
        get(b, w);
        w = ((e >> 13) & 3) + 1;
        addr = e & 0x1fff;
    }
    *bad = 1;
    return 0;
}

/* ------------------------------------------------------------------ band walker (Huffman order -> address) */
typedef struct {
    const uint32_t *ent; int stride; int n;   /* entries (word 0 of each) */
    int b, start, end, win, fbase;
} bandw_t;

static void bw_init(bandw_t *w, const uint32_t *ent, int stride, int n)
{
    w->ent = ent; w->stride = stride; w->n = n; w->b = 0; w->start = 0;
    w->end = ent[0] & 0x3ff; w->fbase = 0;
}

/* advance to the band containing line L (lines are visited in increasing order) */
static void bw_seek(bandw_t *w, int L, int winshift)
{
    while (L >= w->end && w->b < w->n - 1) {
        w->b++;
        w->start = w->end;
        w->end = w->ent[w->b * w->stride] & 0x3ff;
    }
    w->win = (w->ent[w->b * w->stride] >> winshift) & 3;
    if (w->win == 0)
        w->fbase = w->start / 3;
}

static int bw_addr(const bandw_t *w, int L)
{
    if (w->win == 3) return L;
    int f = w->fbase + (L - w->start);
    return 18 * (f / 6) + 6 * w->win + f % 6;
}

/* ------------------------------------------------------------------ requantizer */
static int32_t requant(int is, int q, l3m_t *m)
{
    if (is == 0) return 0;
    uint32_t a = is < 0 ? -is : is;
    uint32_t M; int E, k = 0;
    if (a < 1024) {
        M = POW43_M[a]; E = POW43_E[a];
    } else {
        int bl = 32 - __builtin_clz(a);
        k = bl - 9;
        uint32_t mi = a >> k, frac = a & ((1u << k) - 1);
        uint32_t M1 = POW43_M[mi], M2 = POW43_M[mi + 1];
        int E1 = POW43_E[mi], E2 = POW43_E[mi + 1];
        uint32_t tal = M1 >> (E2 - E1);
        M = tal + ((((M2 - tal) * frac) + (1u << (k - 1))) >> k);
        E = E2;
    }
    int t = 3 * q + 16 * k;
    int a12 = t >= 0 ? t / 12 : -((-t + 11) / 12);
    int bb = t - 12 * a12;
    uint64_t prod = (uint64_t)M * (uint64_t)F12[bb];
    int sh = 12 - E - a12;
    uint64_t mag;
    if (sh <= 0) mag = (uint64_t)1 << 40;
    else if (sh >= 40) mag = 0;
    else mag = (prod + ((uint64_t)1 << (sh - 1))) >> sh;
    if (mag > SAT24) { m->satcnt++; mag = SAT24; }
    return is < 0 ? -(int32_t)mag : (int32_t)mag;
}

/* ------------------------------------------------------------------ SPE commands */
static void cmd_huff(l3m_t *m, int slot)
{
    const uint32_t *d = &m->desc[slot * 64];
    int bt = d[0] >> 30, mix = (d[0] >> 29) & 1, c1t = (d[0] >> 28) & 1;
    int tsel[3] = { (d[0] >> 23) & 31, (d[0] >> 18) & 31, (d[0] >> 13) & 31 };
    int ch = (d[0] >> 12) & 1, bv = d[0] & 0x1ff;
    int reg1 = d[1] & 0x3ff, reg2 = (d[1] >> 16) & 0x3ff;
    uint32_t p3s = d[2] & 0x7fff, p3e = (d[2] >> 16) & 0x7fff;
    int nband = d[3] & 0x3f;
    int buf = m->wbuf;
    int is[576];
    memset(is, 0, sizeof is);
    brd_t b = { m, p3s, (int32_t)((p3e - p3s) & 0x7fff) };
    int line = 0, bad = 0;

    if (bv > 288) { m->err |= 1u << L3D_ERR_BV; bv = 288; }
    int big_end = 2 * bv;
    while (line < big_end && !bad) {
        int t = line < reg1 ? tsel[0] : (line < reg2 ? tsel[1] : tsel[2]);
        int x = 0, y = 0;
        if (t != 0) {
            int p = walk(&b, t, &bad);
            if (bad) break;
            x = p >> 4; y = p & 15;
            int lb = HUFF_LINBITS[t];
            if (lb && x == 15) x += get(&b, lb);
            if (x && get(&b, 1)) x = -x;
            if (lb && y == 15) y += get(&b, lb);
            if (y && get(&b, 1)) y = -y;
        }
        is[line++] = x;
        is[line++] = y;
    }
    if (bad) {                            /* invalid table: the rest of the granule is zero */
        m->err |= 1u << L3D_ERR_HUFF;
        line = 576;
    }
    if (b.left < 0) m->err |= 1u << L3D_ERR_OVER;
    while (line <= 572 && b.left > 0) {
        int p = walk(&b, 32 + c1t, &bad);
        int v[4];
        for (int s = 0; s < 4; s++) {
            v[s] = (p >> (3 - s)) & 1;
            if (v[s] && get(&b, 1)) v[s] = -1;
        }
        if (b.left < 0) break;            /* the quadruple crossed the end: discarded */
        for (int s = 0; s < 4; s++) is[line++] = v[s];
    }

    /* requantize and write in subband order */
    bandw_t w;
    bw_init(&w, &d[L3D_GAIN_W], 1, nband ? nband : 1);
    for (int k = 0; k < 4; k++) m->nz_end[ch][k] = 0;
    for (int L = 0; L < 576; L++) {
        bw_seek(&w, L, 20);
        uint32_t g = d[L3D_GAIN_W + w.b];
        int q = (int)((g >> 10) & 0x3ff); if (q & 0x200) q -= 0x400;
        int bin = (g >> 22) & 31;
        int32_t xr = requant(is[L], q, m);
        m->spec[buf][ch][bw_addr(&w, L)] = xr;
        if (is[L]) m->nz_end[ch][w.win] = L + 1;
        uint32_t ax = xr < 0 ? -xr : xr;
        m->bins[bin] = (m->bins[bin] + ax < m->bins[bin]) ? 0xffffffffu : m->bins[bin] + ax;
    }
    m->meta_bt[buf][ch] = bt;
    m->meta_mix[buf][ch] = mix;
    m->done |= 1u << L3D_DONE_HUFF;
    if (m->stage) m->stage(m->ctx, "xr", buf, ch, m->spec[buf][ch]);
}

static void cmd_stereo(l3m_t *m, int arg)
{
    int32_t *l = m->spec[m->wbuf][0], *r = m->spec[m->wbuf][1];
    if (arg & 2) {
        bandw_t w;
        int n = 0;
        while (n < 64 && (m->stereo[2 * n] & 0x3ff) < 576) n++;
        bw_init(&w, m->stereo, 2, n + 1 > 64 ? 64 : n + 1);
        for (int L = 0; L < 576; L++) {
            bw_seek(&w, L, 12);
            uint32_t e0 = m->stereo[2 * w.b], e1 = m->stereo[2 * w.b + 1];
            int mode = (e0 >> 10) & 3;
            int a = bw_addr(&w, L);
            if (mode == L3D_ST_MS) {
                int64_t M = l[a], S = r[a];
                l[a] = sat24(rr((M + S) * SQRTH, 17), m);
                r[a] = sat24(rr((M - S) * SQRTH, 17), m);
            } else if (mode == L3D_ST_IS) {
                int32_t kl = (int32_t)(e0 >> 14); kl = (kl << 14) >> 14;
                int32_t kr = (int32_t)(e1 & 0x3ffff); kr = (kr << 14) >> 14;
                int64_t x = l[a];
                l[a] = sat24(rr(x * kl, 16), m);
                r[a] = sat24(rr(x * kr, 16), m);
            }
        }
    } else if (arg & 1) {
        for (int a = 0; a < 576; a++) {
            int64_t M = l[a], S = r[a];
            l[a] = sat24(rr((M + S) * SQRTH, 17), m);
            r[a] = sat24(rr((M - S) * SQRTH, 17), m);
        }
    }
    m->done |= 1u << L3D_DONE_STEREO;
    if (m->stage) { m->stage(m->ctx, "stereo", m->wbuf, 0, l); m->stage(m->ctx, "stereo", m->wbuf, 1, r); }
}

static void cmd_alias(l3m_t *m, int ch, int last)
{
    int32_t *x = m->spec[m->wbuf][ch];
    if (last > 31) last = 31;
    for (int sb = 1; sb <= last; sb++)
        for (int i = 0; i < 8; i++) {
            int64_t bu = x[18 * sb - 1 - i], bd = x[18 * sb + i];
            x[18 * sb - 1 - i] = sat24(rr(bu * ALIAS_CS[i] - bd * ALIAS_CA[i], 17), m);
            x[18 * sb + i] = sat24(rr(bd * ALIAS_CS[i] + bu * ALIAS_CA[i], 17), m);
        }
    m->done |= 1u << L3D_DONE_ALIAS;
    if (m->stage) m->stage(m->ctx, "alias", m->wbuf, ch, x);
}

/* ------------------------------------------------------------------ SYN */
static void imdct_sb(l3m_t *m, int32_t *x, int32_t *ov, int sb, int bt)
{
    int32_t y[36];
    if (bt != 2) {
        int32_t zu[18], z[36];
        for (int u = 0; u < 18; u++) {
            int64_t acc = 0;
            for (int k = 0; k < 18; k++) acc += (int64_t)x[18 * sb + k] * COEF[OFF_IM36 + 18 * u + k];
            zu[u] = sat24(rr(acc, 17), m);
        }
        for (int j = 0; j < 9; j++) {
            z[j] = zu[j]; z[17 - j] = -zu[j];
            z[18 + j] = zu[9 + j]; z[35 - j] = zu[9 + j];
        }
        int off = bt == 0 ? OFF_WIN0 : (bt == 1 ? OFF_WIN1 : OFF_WIN3);
        for (int i = 0; i < 36; i++) y[i] = sat24(rr((int64_t)z[i] * COEF[off + i], 16), m);
    } else {
        int64_t acc36[36];
        memset(acc36, 0, sizeof acc36);
        for (int w = 0; w < 3; w++) {
            int32_t zu[6], z[12];
            for (int u = 0; u < 6; u++) {
                int64_t acc = 0;
                for (int k = 0; k < 6; k++) acc += (int64_t)x[18 * sb + 6 * w + k] * COEF[OFF_IM12 + 6 * u + k];
                zu[u] = sat24(rr(acc, 17), m);
            }
            for (int j = 0; j < 3; j++) {
                z[j] = zu[j]; z[5 - j] = -zu[j];
                z[6 + j] = zu[3 + j]; z[11 - j] = zu[3 + j];
            }
            for (int i = 0; i < 12; i++)
                acc36[6 + 6 * w + i] += sat24(rr((int64_t)z[i] * COEF[OFF_WINS + i], 16), m);
        }
        for (int i = 0; i < 36; i++) y[i] = sat24(acc36[i], m);
    }
    if (getenv("L3M_DBG") && atoi(getenv("L3M_DBG")) == (int)m->granules && sb == 0) {
        fprintf(stderr, "gr %u sb0 bt %d y:", m->granules, bt);
        for (int i = 0; i < 36; i++) fprintf(stderr, " %d", y[i]);
        fprintf(stderr, "\nov:");
        for (int i = 0; i < 18; i++) fprintf(stderr, " %d", ov[i]);
        fprintf(stderr, "\n");
    }
    for (int i = 0; i < 18; i++) {
        int32_t o = sat24((int64_t)y[i] + ov[18 * sb + i], m);
        if ((sb & 1) && (i & 1)) o = -o;
        x[18 * sb + i] = o;
        ov[18 * sb + i] = y[18 + i];
    }
}

/* V[n] (n = 0..63) of the standard from C[m]: returns m, *sign (0 => V = 0) */
static int vmap(int n, int *sign)
{
    int p = 16 + n;
    if (p < 32) { *sign = 1; return p; }
    if (p == 32) { *sign = 0; return 0; }
    if (p <= 64) { *sign = -1; return 64 - p; }
    *sign = -1; return p - 64;
}

static void syn(l3m_t *m, int buf)
{
    int nch = m->meta_mono[buf] ? 1 : 2;
    for (int ch = 0; ch < nch; ch++) {
        int bt = m->meta_bt[buf][ch], mix = m->meta_mix[buf][ch];
        for (int sb = 0; sb < 32; sb++)
            imdct_sb(m, m->spec[buf][ch], m->ov[ch], sb, (bt == 2 && mix && sb < 2) ? 0 : bt);
        if (m->stage) m->stage(m->ctx, "imdct", buf, ch, m->spec[buf][ch]);
    }
    for (int s = 0; s < 18; s++) {
        int16_t out[2][32];
        m->slot = (m->slot + 1) & 15;
        for (int ch = 0; ch < nch; ch++) {
            int32_t *x = m->spec[buf][ch];
            for (int mm = 0; mm < 32; mm++) {
                int64_t acc = 0;
                for (int k = 0; k < 32; k++)
                    acc += (int64_t)x[18 * k + s] * COEF[OFF_COS128 + ((mm * (2 * k + 1)) & 127)];
                m->U[ch][m->slot][mm] = sat24(rr(acc, 17), m);
            }
            for (int j = 0; j < 32; j++) {
                int64_t acc = 0;
                for (int i = 0; i < 16; i++) {
                    int sg, mm = vmap(j + 32 * (i & 1), &sg);
                    if (!sg) continue;
                    int64_t p = (int64_t)COEF[OFF_D + 32 * i + j] * m->U[ch][(m->slot - i) & 15][mm];
                    acc += sg > 0 ? p : -p;
                }
                out[ch][j] = sat16(rr(acc, 21));
            }
        }
        if (m->pcm)
            for (int j = 0; j < 32; j++)
                m->pcm(m->ctx, out[0][j], nch == 2 ? out[1][j] : out[0][j]);
    }
    m->granules++;
    m->done |= 1u << L3D_DONE_SYN;
}

static void reset_state(l3m_t *m, int full)
{
    memset(m->ov, 0, sizeof m->ov);
    memset(m->U, 0, sizeof m->U);
    m->slot = 0;
    if (full) {
        memset(m->spec, 0, sizeof m->spec);
        memset(m->meta_bt, 0, sizeof m->meta_bt);
        memset(m->meta_mix, 0, sizeof m->meta_mix);
        memset(m->meta_mono, 0, sizeof m->meta_mono);
        memset(m->nz_end, 0, sizeof m->nz_end);
        memset(m->bins, 0, sizeof m->bins);
        m->wbuf = 0; m->done = m->err = 0;
    }
}

void l3m_init(l3m_t *m, l3m_pcm_fn pcm, l3m_stage_fn stage, void *ctx)
{
    memset(m, 0, sizeof *m);
    m->pcm = pcm; m->stage = stage; m->ctx = ctx;
    m->ctrl = 4;
}

static void command(l3m_t *m, uint32_t c)
{
    int op = c >> 28, arg = (c >> 16) & 0xff, ch = (c >> 2) & 1, slot = c & 3;
    switch (op) {
    case L3D_OP_HUFF: cmd_huff(m, slot); break;
    case L3D_OP_STEREO: cmd_stereo(m, arg); break;
    case L3D_OP_ALIAS: cmd_alias(m, ch, arg); break;
    case L3D_OP_ZERO:
        memset(m->spec[m->wbuf][ch], 0, sizeof m->spec[0][0]);
        m->meta_bt[m->wbuf][ch] = 0; m->meta_mix[m->wbuf][ch] = 0;
        for (int k = 0; k < 4; k++) m->nz_end[ch][k] = 0;
        break;
    case L3D_OP_COMMIT: {
        int b = m->wbuf;
        m->meta_mono[b] = arg & 1;
        memcpy(m->bins_latched, m->bins, sizeof m->bins);
        memset(m->bins, 0, sizeof m->bins);
        m->wbuf ^= 1;
        m->done |= 1u << L3D_DONE_COMMIT;
        syn(m, b);
        break;
    }
    case L3D_OP_MARK: m->mark_id = arg; m->done |= 1u << L3D_DONE_MARK; break;
    case L3D_OP_FLUSH: reset_state(m, 0); break;
    default: break;
    }
}

void l3m_write(l3m_t *m, uint32_t off, uint32_t val)
{
    off &= 0xfffc;
    if (off >= L3D_RES && off < L3D_RES + 4096) {
        for (int i = 0; i < 4; i++) m->res[off - L3D_RES + i] = val >> (8 * i);
    } else if (off >= 0x2000 && off < 0x2400) {
        m->desc[(off - 0x2000) / 4] = val;
    } else if (off >= L3D_STEREO && off < L3D_STEREO + 512) {
        m->stereo[(off - L3D_STEREO) / 4] = val;
    } else switch (off) {
    case L3D_CTRL:
        if (val & 1) reset_state(m, 1);
        if (val & 2) reset_state(m, 0);
        m->ctrl = val & ~3u;
        break;
    case L3D_STATUS: m->done &= ~((val >> 8) & 0xff); m->err &= ~((val >> 16) & 0xff); break;
    case L3D_CMD: command(m, val); break;
    case L3D_RES_WPTR: m->res_wptr = val & 0x1fff; break;
    case L3D_CYC_SPE: case L3D_CYC_SYN: break;
    case L3D_SATCNT: m->satcnt = 0; break;
    default: break;
    }
}

uint32_t l3m_read(l3m_t *m, uint32_t off)
{
    off &= 0xfffc;
    if (off >= L3D_RES && off < L3D_RES + 4096) {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= (uint32_t)m->res[off - L3D_RES + i] << (8 * i);
        return v;
    }
    if (off >= 0x2000 && off < 0x2400) return m->desc[(off - 0x2000) / 4];
    if (off >= L3D_STEREO && off < L3D_STEREO + 512) return m->stereo[(off - L3D_STEREO) / 4];
    if (off >= L3D_BINS && off < L3D_BINS + 128) return m->bins_latched[(off - L3D_BINS) / 4];
    if (off >= 0x020 && off < 0x040) return m->nz_end[(off - 0x20) / 16][((off - 0x20) / 4) & 3];
    switch (off) {
    case L3D_ID: return 0x4C334431;
    case L3D_CTRL: return m->ctrl;
    case L3D_STATUS:
        return L3D_ST_IDLE | L3D_ST_SPEIDLE | (m->done << 8) | (m->err << 16) | (15u << 28);
    case L3D_RES_WPTR: return m->res_wptr;
    case L3D_MARK_ID: return m->mark_id;
    case L3D_GRANULES: return m->granules;
    case L3D_SATCNT: return m->satcnt;
    default: return 0;
    }
}
