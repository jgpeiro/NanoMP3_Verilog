/* L3D register map (offsets from the L3D base, 0x3000_0000 on the SoC).
 * Shared by the firmware, the C model and the test benches. */
#pragma once

#define L3D_ID          0x000   /* "L3D1" */
#define L3D_CTRL        0x004   /* [0] RESET (W1), [1] FLUSH (W1), [2] AUTO_SYN, [23:16] IRQ_EN */
#define L3D_STATUS      0x008   /* see L3D_ST_* ; DONE/ERR are W1C */
#define L3D_CMD         0x00C   /* push a command: OP[31:28] ARG[23:16] CH[3:2] SLOT[1:0] */
#define L3D_RES_WPTR    0x010   /* [12:0] reservoir byte write pointer (with wrap bit) */
#define L3D_MARK_ID     0x01C
#define L3D_NZ_END(ch, w) (0x020 + 16 * (ch) + 4 * (w))  /* w = 0..2 short windows, 3 long */
#define L3D_CYC_SPE     0x040
#define L3D_CYC_SYN     0x044
#define L3D_GRANULES    0x048
#define L3D_SATCNT      0x04C
#define L3D_PCM_TH      0x050
#define L3D_RES         0x1000  /* 4 KB ring, stream byte k at RES + k (read back for scalefactors) */
#define L3D_DESC(slot)  (0x2000 + 256 * (slot))          /* 64 words per slot */
#define L3D_STEREO      0x2400  /* 64 entries x 2 words */
#define L3D_BINS        0x3400  /* 32 words, bins of the last COMMIT */

#define L3D_RES_BYTES   4096
#define L3D_RES_BITS    32768

/* STATUS */
#define L3D_ST_IDLE      (1u << 0)   /* command FIFO empty, SPE and SYN idle */
#define L3D_ST_SPE       (1u << 1)
#define L3D_ST_SYN       (1u << 2)
#define L3D_ST_RESFULL   (1u << 3)
#define L3D_ST_SPEIDLE   (1u << 7)   /* command FIFO empty and SPE idle */
#define L3D_ST_DONE(b)   (1u << (8 + (b)))
#define L3D_ST_ERR(b)    (1u << (16 + (b)))
#define L3D_ST_FULL_A    (1u << 26)
#define L3D_ST_FULL_B    (1u << 27)
#define L3D_ST_FREE(st)  (((st) >> 28) & 15)

#define L3D_DONE_HUFF    0
#define L3D_DONE_STEREO  1
#define L3D_DONE_ALIAS   2
#define L3D_DONE_COMMIT  3
#define L3D_DONE_SYN     4
#define L3D_DONE_MARK    5
#define L3D_DONE_PCMLOW  6

#define L3D_ERR_HUFF     0   /* bad code, invalid table */
#define L3D_ERR_BV       1   /* big_values > 288 */
#define L3D_ERR_OVER     2   /* part 3 read past its end */
#define L3D_ERR_CMDOVF   3
#define L3D_ERR_SAT      5

/* commands */
#define L3D_OP_HUFF      1
#define L3D_OP_STEREO    2   /* ARG bit0 MS, bit1 IS (use the stereo table) */
#define L3D_OP_ALIAS     3   /* ARG = last boundary (31 long, 1 mixed), CH */
#define L3D_OP_COMMIT    4   /* ARG bit0 = mono */
#define L3D_OP_ZERO      5   /* CH */
#define L3D_OP_MARK      6   /* ARG = id */
#define L3D_OP_FLUSH     7
#define L3D_CMDW(op, arg, ch, slot) (((uint32_t)(op) << 28) | ((uint32_t)(arg) << 16) | ((ch) << 2) | (slot))

/* descriptor word 0 */
#define L3D_D0(bt, mix, c1t, t0, t1, t2, ch, bv) \
    (((uint32_t)(bt) << 30) | ((uint32_t)(mix) << 29) | ((uint32_t)(c1t) << 28) | ((uint32_t)(t0) << 23) | \
     ((uint32_t)(t1) << 18) | ((uint32_t)(t2) << 13) | ((uint32_t)(ch) << 12) | (uint32_t)(bv))
#define L3D_D1(reg1, reg2)  ((uint32_t)(reg1) | ((uint32_t)(reg2) << 16))
#define L3D_D2(p3s, p3e)    (((uint32_t)(p3s) & 0x7fff) | (((uint32_t)(p3e) & 0x7fff) << 16))
#define L3D_D3(nband)       ((uint32_t)(nband))
#define L3D_GAIN_W          8      /* first gain word */
/* gain entry: END_LINE[9:0] Q[19:10] (signed) WIN[21:20] (3 = long) BIN[26:22] */
#define L3D_GAIN(end, q, win, bin) \
    ((uint32_t)(end) | (((uint32_t)(q) & 0x3ff) << 10) | ((uint32_t)(win) << 20) | ((uint32_t)(bin) << 22))
/* stereo entry word 0: END_LINE[9:0] MODE[11:10] WIN[13:12] kL[31:14]; word 1: kR[17:0] */
#define L3D_ST_LR 0
#define L3D_ST_MS 1
#define L3D_ST_IS 2
#define L3D_STE0(end, mode, win, kl) \
    ((uint32_t)(end) | ((uint32_t)(mode) << 10) | ((uint32_t)(win) << 12) | (((uint32_t)(kl) & 0x3ffff) << 14))
#define L3D_STE1(kr) ((uint32_t)(kr) & 0x3ffff)
