#include "playlist.h"
#include "lib.h"
#include "hal/hw.h"
#include "ff/ff.h"

pls_t pls = { "/", 0, REP_ALL, 0 };
static dent_t *const ents = (dent_t *)(uintptr_t)DIRCACHE;
static uint16_t *const order = (uint16_t *)(uintptr_t)(DIRCACHE + PLS_MAX * sizeof(dent_t));
static uint16_t *const perm = (uint16_t *)(uintptr_t)(DIRCACHE + PLS_MAX * sizeof(dent_t) + 2 * PLS_MAX);
static uint32_t rng = 0x12345678;

static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static int is_mp3(const char *n)
{
    const char *d = strrchr(n, '.');
    return d && !strcasecmp(d, ".mp3");
}
static int cmp(int a, int b)
{
    const dent_t *x = &ents[a], *y = &ents[b];
    if (x->dir != y->dir) return y->dir - x->dir;
    if (x->name[0] == '.' && x->name[1] == '.') return -1;
    if (y->name[0] == '.' && y->name[1] == '.') return 1;
    return strcasecmp(x->name, y->name);
}

int pls_join(const char *rel, char *out, int cap)
{
    char tmp[192];
    if (rel[0] == '/') strncpy(tmp, rel, sizeof tmp);
    else snprintf(tmp, sizeof tmp, "%s%s%s", pls.cwd, strcmp(pls.cwd, "/") ? "/" : "", rel);
    /* normalise: remove "." and resolve ".." */
    char *o = out; *o = 0;
    const char *p = tmp;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != '/') p++;
        int n = p - s;
        if (n == 1 && s[0] == '.') continue;
        if (n == 2 && s[0] == '.' && s[1] == '.') {
            char *q = strrchr(out, '/');
            if (q) *q = 0;
            o = out + strlen(out);
            continue;
        }
        if ((o - out) + n + 2 >= cap) return -1;
        *o++ = '/';
        memcpy(o, s, n); o += n; *o = 0;
    }
    if (!out[0]) { out[0] = '/'; out[1] = 0; }
    return 0;
}

int pls_scan(const char *path)
{
    char full[192];
    if (pls_join(path, full, sizeof full)) return 3;
    DIR d;
    FILINFO fi;
    if (f_opendir(&d, full) != FR_OK) return 4;
    int n = 0;
    if (strcmp(full, "/")) {
        ents[0].dir = 1; ents[0].size = 0; strcpy(ents[0].name, "..");
        n = 1;
    }
    while (n < PLS_MAX && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fattrib & (AM_HID | AM_SYS)) continue;
        int dir = (fi.fattrib & AM_DIR) != 0;
        if (!dir && !is_mp3(fi.fname)) continue;
        ents[n].dir = dir;
        ents[n].size = fi.fsize;
        strncpy(ents[n].name, fi.fname, sizeof ents[n].name);
        n++;
    }
    f_closedir(&d);
    strcpy(pls.cwd, full);
    pls.count = n;
    /* shell sort of the index */
    for (int i = 0; i < n; i++) order[i] = i;
    for (int gap = n / 2; gap > 0; gap /= 2)
        for (int i = gap; i < n; i++) {
            uint16_t t = order[i];
            int j = i;
            for (; j >= gap && cmp(order[j - gap], t) > 0; j -= gap) order[j] = order[j - gap];
            order[j] = t;
        }
    pls_set_shuffle(pls.shuffle);
    return 0;
}

const dent_t *pls_get(int i) { return (i >= 0 && i < pls.count) ? &ents[order[i]] : 0; }

int pls_path(int i, char *buf, int cap)
{
    const dent_t *e = pls_get(i);
    if (!e) return -1;
    return pls_join(e->name, buf, cap);
}

int pls_find(const char *name)
{
    for (int i = 0; i < pls.count; i++) if (!strcasecmp(pls_get(i)->name, name)) return i;
    return -1;
}

void pls_set_shuffle(int on)
{
    pls.shuffle = on;
    rng ^= REG(SYS_CYCLE_LO) | 1;
    for (int i = 0; i < pls.count; i++) perm[i] = i;
    for (int i = pls.count - 1; i > 0; i--) {             /* Fisher-Yates */
        int j = rnd() % (i + 1);
        uint16_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
}

static int step(int cur, int dir, int wrap)
{
    int n = pls.count;
    if (!n) return -1;
    int pos = cur;
    if (pls.shuffle) { for (pos = 0; pos < n && perm[pos] != cur; pos++) continue; if (pos == n) pos = -1; }
    for (int k = 0; k < n; k++) {
        pos += dir;
        if (pos >= n || pos < 0) { if (!wrap) return -1; pos = pos < 0 ? n - 1 : 0; }
        int idx = pls.shuffle ? perm[pos] : pos;
        if (!pls_get(idx)->dir) return idx;
    }
    return -1;
}
int pls_next(int cur, int manual)
{
    if (!manual && pls.repeat == REP_ONE && cur >= 0) return cur;
    return step(cur, 1, pls.repeat == REP_ALL);
}
int pls_prev(int cur) { return step(cur, -1, 1); }
