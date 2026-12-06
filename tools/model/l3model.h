/* Bit-accurate functional model of the L3D Layer III decoder (the contract for rtl/l3d).
 * Register-level: the caller writes and reads L3D offsets (fw/hal/l3d_regs.h); commands run to
 * completion when they are written, and COMMIT runs the synthesis engine at once. */
#pragma once
#include <stdint.h>

typedef void (*l3m_pcm_fn)(void *ctx, int16_t l, int16_t r);
typedef void (*l3m_stage_fn)(void *ctx, const char *stage, int buf, int ch, const int32_t *x576);

typedef struct l3m {
    uint8_t res[4096];
    uint32_t desc[256];
    uint32_t stereo[128];
    int32_t spec[2][2][576];        /* [buffer][channel][line], subband order */
    uint8_t meta_bt[2][2], meta_mix[2][2], meta_mono[2];
    int32_t ov[2][576];             /* overlap tails */
    int32_t U[2][16][32];           /* synthesis history: C[m] per slot */
    int slot;                       /* newest synthesis slot */
    int wbuf;                       /* SPE write buffer */
    uint32_t nz_end[2][4];
    uint32_t done, err, mark_id, satcnt, granules, res_wptr, ctrl;
    uint32_t bins[32], bins_latched[32];
    l3m_pcm_fn pcm;
    l3m_stage_fn stage;
    void *ctx;
} l3m_t;

void l3m_init(l3m_t *m, l3m_pcm_fn pcm, l3m_stage_fn stage, void *ctx);
void l3m_write(l3m_t *m, uint32_t off, uint32_t val);
uint32_t l3m_read(l3m_t *m, uint32_t off);
