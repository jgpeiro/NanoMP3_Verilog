/* ID3v2.2/2.3/2.4 and ID3v1 text fields, converted to UTF-8. */
#include "player.h"
#include "lib.h"

static void put_cp(char **o, char *end, uint32_t c)
{
    char *p = *o;
    if (c < 0x80) { if (p + 1 < end) *p++ = c; }
    else if (c < 0x800) { if (p + 2 < end) { *p++ = 0xC0 | (c >> 6); *p++ = 0x80 | (c & 63); } }
    else if (p + 3 < end) { *p++ = 0xE0 | (c >> 12); *p++ = 0x80 | ((c >> 6) & 63); *p++ = 0x80 | (c & 63); }
    *o = p;
}

/* text frame payload (encoding byte first) to a UTF-8 string */
static void text(const uint8_t *p, uint32_t n, char *dst, int cap)
{
    char *o = dst, *end = dst + cap;
    if (!n) { *dst = 0; return; }
    uint8_t enc = *p++; n--;
    if (enc == 1 || enc == 2) {
        int be = enc == 2;
        if (n >= 2 && enc == 1) { be = p[0] == 0xFE; p += 2; n -= 2; }
        for (uint32_t i = 0; i + 1 < n; i += 2) {
            uint32_t c = be ? (p[i] << 8) | p[i + 1] : p[i] | (p[i + 1] << 8);
            if (!c) break;
            if (c >= 0xD800 && c < 0xE000) c = '?';
            put_cp(&o, end, c);
        }
    } else {
        for (uint32_t i = 0; i < n && p[i]; i++) {
            if (enc == 3) { if (o + 1 < end) *o++ = p[i]; }
            else put_cp(&o, end, p[i]);
        }
    }
    *o = 0;
    while (o > dst && o[-1] == ' ') *--o = 0;
}

int id3_read(const uint8_t *b, uint32_t n, tags_t *t)
{
    if (n < 10 || b[0] != 'I' || b[1] != 'D' || b[2] != '3') return 0;
    int ver = b[3];
    uint32_t size = ((b[6] & 127) << 21) | ((b[7] & 127) << 14) | ((b[8] & 127) << 7) | (b[9] & 127);
    uint32_t p = 10, end = 10 + size;
    if (end > n) end = n;
    if (ver >= 3 && (b[5] & 0x40)) {                       /* extended header */
        uint32_t es = ver == 4 ? (((b[10] & 127) << 21) | ((b[11] & 127) << 14) | ((b[12] & 127) << 7) | (b[13] & 127))
                               : ((uint32_t)b[10] << 24 | b[11] << 16 | b[12] << 8 | b[13]) + 4;
        p += es;
    }
    int hl = ver == 2 ? 6 : 10;
    while (p + hl <= end && b[p]) {
        uint32_t fs;
        char id[5] = {0};
        if (ver == 2) { memcpy(id, b + p, 3); fs = (b[p + 3] << 16) | (b[p + 4] << 8) | b[p + 5]; }
        else {
            memcpy(id, b + p, 4);
            fs = ver == 4 ? (((b[p + 4] & 127) << 21) | ((b[p + 5] & 127) << 14) | ((b[p + 6] & 127) << 7) | (b[p + 7] & 127))
                          : ((uint32_t)b[p + 4] << 24 | b[p + 5] << 16 | b[p + 6] << 8 | b[p + 7]);
        }
        p += hl;
        if (p + fs > end) break;
        const uint8_t *d = b + p;
        if (!strcmp(id, "TIT2") || !strcmp(id, "TT2")) text(d, fs, t->title, sizeof t->title);
        else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1")) text(d, fs, t->artist, sizeof t->artist);
        else if (!strcmp(id, "TALB") || !strcmp(id, "TAL")) text(d, fs, t->album, sizeof t->album);
        else if (!strcmp(id, "TYER") || !strcmp(id, "TDRC") || !strcmp(id, "TYE")) { text(d, fs, t->year, sizeof t->year); t->year[4] = 0; }
        else if (!strcmp(id, "TRCK") || !strcmp(id, "TRK")) text(d, fs, t->track, sizeof t->track);
        p += fs;
    }
    return t->title[0] != 0;
}

static void v1(const uint8_t *p, int n, char *dst, int cap)
{
    const uint8_t q[1] = {0};
    char *o = dst, *end = dst + cap;
    (void)q;
    for (int i = 0; i < n && p[i]; i++) put_cp(&o, end, p[i]);
    *o = 0;
    while (o > dst && o[-1] == ' ') *--o = 0;
}

int id3v1_read(const uint8_t *b, tags_t *t)
{
    if (b[0] != 'T' || b[1] != 'A' || b[2] != 'G') return 0;
    v1(b + 3, 30, t->title, sizeof t->title);
    v1(b + 33, 30, t->artist, sizeof t->artist);
    v1(b + 63, 30, t->album, sizeof t->album);
    v1(b + 93, 4, t->year, sizeof t->year);
    if (b[125] == 0 && b[126]) snprintf(t->track, sizeof t->track, "%d", b[126]);
    return 1;
}
