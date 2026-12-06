/* File-level helpers: ID3v2 skipping, frame synchronisation, Xing/Info/VBRI detection. */
#pragma once
#include <stdint.h>
#include "mp3fe.h"

long mp3_skip_id3(const uint8_t *b, long n);                 /* offset after an ID3v2 tag at b */
long mp3_find_frame(const uint8_t *b, long n, long pos, mp3_hdr_t *h); /* -1 if none */
int mp3_is_info_frame(const uint8_t *frame, const mp3_hdr_t *h);
/* Xing/Info frame count (0 if absent) */
uint32_t mp3_info_frames(const uint8_t *frame, const mp3_hdr_t *h);
