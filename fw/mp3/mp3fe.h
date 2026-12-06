/* MP3 front end: frame headers, side information, scalefactors and L3D descriptors.
 * Portable C: the same file runs on the PicoRV32 (hal/l3d_hal.c, memory-mapped L3D) and on the
 * PC against the C model (tools/native). It never touches a spectral sample. */
#pragma once
#include <stdint.h>

typedef struct {
    uint8_t ver;          /* 1 = MPEG-1, 2 = MPEG-2, 25 = MPEG-2.5 */
    uint8_t crc;          /* 1 if a CRC follows the header */
    uint8_t pad;
    uint8_t mode;         /* 0 stereo, 1 joint, 2 dual, 3 mono */
    uint8_t modext;       /* bit 1 = M/S, bit 0 = intensity */
    uint8_t nch;
    uint8_t granules;     /* 2 (MPEG-1) or 1 */
    uint8_t sri;          /* 0..8: 44.1, 48, 32, 22.05, 24, 16, 11.025, 12, 8 kHz */
    uint16_t kbps;
    uint32_t hz;
    uint16_t bytes;       /* frame length in bytes */
    uint16_t side;        /* side information bytes */
} mp3_hdr_t;

/* side information of one granule and channel */
typedef struct {
    uint16_t part23, bv, sfc;
    uint8_t gg, ws, bt, mix, tsel[3], sbg[3], r0, r1, pre, sfs, c1t;
} mp3_gch_t;

typedef struct {
    uint32_t wptr;          /* reservoir bytes written since reset (ring address = wptr % 4096) */
    uint32_t valid;         /* bytes of main data currently usable in the reservoir */
    int last_sri;
    int8_t eq[10];          /* equalizer, in steps of 1.5 dB (q units) */
    uint8_t sf_prev[2][40]; /* granule 0 scalefactors, for scfsi */
    uint8_t bins_on;
    /* statistics */
    uint32_t frames, skipped, errors;
} mp3fe_t;

int mp3_parse_header(const uint8_t *h, mp3_hdr_t *hdr);   /* returns the frame length or 0 */
void mp3fe_init(mp3fe_t *fe);
void mp3fe_reset(mp3fe_t *fe);                             /* new file or seek */
int mp3fe_frame(mp3fe_t *fe, const uint8_t *frame, const mp3_hdr_t *hdr);
