#include <stdarg.h>
#include "hw.h"
#include "disp.h"
#include "../lib.h"

void disp_init(void)
{
    REG(DISP_CTRL) = 0;
    REG(DISP_FB) = FB0 - SDRAM_BASE;
    for (int i = 0; i < TXT_COLS * TXT_ROWS; i++) REG(DISP_TEXT(i)) = 0x2000;
    for (int r = 0; r < TXT_ROWS; r++) REG(DISP_SCROLL(r)) = 0;
}
uint32_t disp_frame_count(void) { return REG(DISP_STATUS) >> 16; }

void txt_cell(int row, int col, uint8_t glyph, uint8_t fg, uint8_t bg)
{
    if ((unsigned)row < TXT_ROWS && (unsigned)col < TXT_COLS)
        REG(DISP_TEXT(row * TXT_COLS + col)) = ((uint32_t)glyph << 8) | ((fg & 15) << 4) | (bg & 15);
}
uint16_t txt_get(int row, int col) { return REG(DISP_TEXT(row * TXT_COLS + col)); }

uint32_t utf8_next(const char **ps)
{
    const uint8_t *s = (const uint8_t *)*ps;
    uint32_t c = *s++;
    if (c >= 0xC0) {
        int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        c &= 0x3F >> n;
        while (n-- && (*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    }
    *ps = (const char *)s;
    return c;
}

int txt_put(int row, int col, int w, const char *s, uint8_t fg, uint8_t bg)
{
    int n = 0;
    while (*s && n < w) {
        uint32_t c = utf8_next(&s);
        if (c < 0x20 && c != 0) { if (c > 0x17) c = '?'; }       /* icons 0x01-0x17 pass */
        else if (c >= 0x7F && c < 0xA0) c = '?';
        else if (c > 0xFF) c = '?';
        txt_cell(row, col + n++, c, fg, bg);
    }
    int k = n;
    for (; k < w; k++) txt_cell(row, col + k, ' ', fg, bg);
    return n;
}
int txt_printf(int row, int col, int w, uint8_t fg, uint8_t bg, const char *fmt, ...)
{
    char b[64];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    return txt_put(row, col, w, b, fg, bg);
}
void txt_clear(int row0, int nrows)
{
    for (int i = row0 * TXT_COLS; i < (row0 + nrows) * TXT_COLS; i++) REG(DISP_TEXT(i)) = 0x2000;
}

void blt_wait(void) { while (REG(DISP_BLT_CMD) & 1) ; }
static void blt_go(uint32_t op, int x, int y, int w, int h)
{
    blt_wait();
    REG(DISP_BLT_DST) = (FB0 - SDRAM_BASE) + (uint32_t)y * 1024 + (uint32_t)x * 2;
    REG(DISP_BLT_WH) = (uint32_t)w | ((uint32_t)h << 16);
    REG(DISP_BLT_CMD) = op;
}
void blt_fill(int x, int y, int w, int h, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    blt_wait();
    REG(DISP_BLT_COL) = c;
    REG(DISP_BLT_STRIDE) = 4 | (1024u << 16);
    blt_go(BLT_FILL, x, y, w, h);
}
void blt_grad(int x, int y, int w, int h, uint16_t c0, uint16_t c1)
{
    if (w <= 0 || h <= 0) return;
    blt_wait();
    REG(DISP_BLT_COL) = c0 | ((uint32_t)c1 << 16);
    REG(DISP_BLT_RECIP) = h > 1 ? 65535u / (uint32_t)(h - 1) : 0;
    REG(DISP_BLT_STRIDE) = 4 | (1024u << 16);
    blt_go(BLT_GRAD, x, y, w, h);
}
void blt_expand(int x, int y, int w, int h, uint32_t src, int sstride, uint16_t fg, uint16_t bg, int transp)
{
    blt_wait();
    REG(DISP_BLT_SRC) = src - SDRAM_BASE;
    REG(DISP_BLT_COL) = fg | ((uint32_t)bg << 16);
    REG(DISP_BLT_STRIDE) = (uint32_t)sstride | (1024u << 16);
    blt_go(BLT_EXPAND | (transp ? BLT_TRANSP : 0), x, y, w, h);
}
void disp_scroll(int row, int split_cells, int offset_px)
{
    REG(DISP_SCROLL(row)) = ((uint32_t)split_cells << 16) | (uint32_t)offset_px;
}
