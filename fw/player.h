/* Player: file read-ahead ring, frame sync, L3D feeding, transport, seeking. */
#pragma once
#include <stdint.h>
#include "mp3/mp3fe.h"

enum { PS_IDLE, PS_PRIME, PS_PLAY, PS_PAUSE, PS_DRAIN };

typedef struct {
    char title[64], artist[48], album[48], year[8], track[8];
} tags_t;

typedef struct {
    int state;
    int idx;                    /* playlist index of the current file, -1 if none */
    char name[128];
    mp3_hdr_t hdr;              /* first header of the stream */
    uint32_t fsize, audio_start;
    uint32_t total_frames;      /* from Xing/VBRI, 0 if unknown */
    uint32_t dur_ms;            /* duration (estimated for VBR without a header) */
    uint32_t frames;            /* frames fed since the start of the file (position) */
    uint32_t pos_base_ms;       /* position of the first fed frame after a seek */
    uint32_t bits;              /* sum of frame bytes * 8, for the average bitrate */
    uint8_t vbr, has_toc, toc[100];
    uint32_t resyncs, errors, total_fed;
    uint32_t eof_ms;
    tags_t tags;
    mp3fe_t fe;
} player_t;

extern player_t pl;

void player_init(void);
int  player_open(const char *path, int idx);   /* 0 or an ERR code (4 not found, 5 no frames, 6 FS) */
int  player_poll(void);                         /* returns 1 when it did work */
void player_pause(int on);
void player_stop(void);
int  player_seek_ms(uint32_t ms);
uint32_t player_pos_ms(void);
int  player_bench(const char *path, uint32_t nframes, uint32_t *cyc, uint32_t *done, uint32_t *audio_ms);
/* called by the player when a file has been fully fed (gapless: open the next one now) */
extern void app_track_end(int idx);
int id3_read(const uint8_t *buf, uint32_t n, tags_t *t);      /* id3.c: ID3v2, returns 1 if a tag was read */
int id3v1_read(const uint8_t *b128, tags_t *t);
