/* Display: text layer, palette, blitter, visualizer, sprite. */
#pragma once
#include <stdint.h>

#define TXT_COLS 60
#define TXT_ROWS 17
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

#define DC_EN     0x01
#define DC_FB     0x02
#define DC_VIS    0x04
#define DC_TEXT   0x08
#define DC_SEG    0x20

#define BLT_FILL   0
#define BLT_GRAD   1
#define BLT_COPY   2
#define BLT_EXPAND 3
#define BLT_TRANSP 0x100

void disp_init(void);
uint32_t disp_frame_count(void);                  /* frame counter */
void txt_cell(int row, int col, uint8_t glyph, uint8_t fg, uint8_t bg);
/* text with UTF-8 to Latin-1 conversion, clipped to w cells and padded with spaces; returns cells */
int txt_put(int row, int col, int w, const char *s, uint8_t fg, uint8_t bg);
int txt_printf(int row, int col, int w, uint8_t fg, uint8_t bg, const char *fmt, ...);
void txt_clear(int row0, int nrows);
uint16_t txt_get(int row, int col);
void blt_wait(void);
void blt_fill(int x, int y, int w, int h, uint16_t c);
void blt_grad(int x, int y, int w, int h, uint16_t c0, uint16_t c1);   /* vertical */
void blt_expand(int x, int y, int w, int h, uint32_t src, int sstride, uint16_t fg, uint16_t bg, int transp);  /* x even */
void disp_scroll(int row, int split_cells, int offset_px);
uint32_t utf8_next(const char **s);
