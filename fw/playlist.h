/* The playlist is the current folder: entries cached in SDRAM, sorted, folders first. */
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t size;
    uint8_t dir;
    uint8_t pad[3];
    char name[120];
} dent_t;

#define PLS_MAX 1024
enum { REP_OFF, REP_ONE, REP_ALL };

typedef struct {
    char cwd[192];
    int count;
    int repeat;
    int shuffle;
} pls_t;
extern pls_t pls;

int pls_scan(const char *path);              /* 0 or ERR code; path absolute or relative to cwd */
const dent_t *pls_get(int i);
int pls_path(int i, char *buf, int cap);     /* full path of entry i */
int pls_find(const char *name);              /* index by name, -1 */
int pls_next(int cur, int manual);           /* next file to play, -1 at the end */
int pls_prev(int cur);
void pls_set_shuffle(int on);
int pls_join(const char *rel, char *out, int cap);   /* resolve rel against cwd (handles ..) */
