#include "mp3file.h"

long mp3_skip_id3(const uint8_t *b, long n)
{
    if (n >= 10 && b[0] == 'I' && b[1] == 'D' && b[2] == '3') {
        long sz = ((long)(b[6] & 127) << 21) | ((b[7] & 127) << 14) | ((b[8] & 127) << 7) | (b[9] & 127);
        sz += 10 + ((b[5] & 0x10) ? 10 : 0);
        return sz < n ? sz : n;
    }
    return 0;
}

/* a frame is accepted when its header is valid and the next header (if inside the buffer)
 * is valid and has the same version, layer and sample rate */
long mp3_find_frame(const uint8_t *b, long n, long pos, mp3_hdr_t *h)
{
    for (; pos + 4 <= n; pos++) {
        if (b[pos] != 0xff || (b[pos + 1] & 0xe0) != 0xe0) continue;
        int len = mp3_parse_header(b + pos, h);
        if (!len || pos + len > n) continue;
        if (pos + len + 4 <= n) {
            mp3_hdr_t h2;
            if (!mp3_parse_header(b + pos + len, &h2) || h2.sri != h->sri) continue;
        }
        return pos;
    }
    return -1;
}

static const uint8_t *info_tag(const uint8_t *frame, const mp3_hdr_t *h)
{
    const uint8_t *p = frame + 4 + (h->crc ? 2 : 0) + h->side;
    if ((p[0] == 'X' && p[1] == 'i' && p[2] == 'n' && p[3] == 'g') ||
        (p[0] == 'I' && p[1] == 'n' && p[2] == 'f' && p[3] == 'o')) return p;
    return 0;
}

int mp3_is_info_frame(const uint8_t *frame, const mp3_hdr_t *h)
{
    const uint8_t *v = frame + 36;
    if (info_tag(frame, h)) return 1;
    if (h->bytes > 40 && v[0] == 'V' && v[1] == 'B' && v[2] == 'R' && v[3] == 'I') return 1;
    return 0;
}

uint32_t mp3_info_frames(const uint8_t *frame, const mp3_hdr_t *h)
{
    const uint8_t *p = info_tag(frame, h);
    if (p && (p[7] & 1))
        return ((uint32_t)p[8] << 24) | ((uint32_t)p[9] << 16) | ((uint32_t)p[10] << 8) | p[11];
    const uint8_t *v = frame + 36;
    if (v[0] == 'V' && v[1] == 'B' && v[2] == 'R' && v[3] == 'I')
        return ((uint32_t)v[14] << 24) | ((uint32_t)v[15] << 16) | ((uint32_t)v[16] << 8) | v[17];
    return 0;
}
