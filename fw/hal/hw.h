/* NanoMP3 hardware: base addresses and register offsets (design document, Appendix A). */
#pragma once
#include <stdint.h>

#define REG(a)          (*(volatile uint32_t *)(uintptr_t)(a))
#define CLK_HZ          54000000u

#define SDRAM_BASE      0x10000000u
#define FB0             (SDRAM_BASE + 0x000000u)   /* framebuffer 512 x 272 x 2 B, stride 1 KB */
#define ASSETS          (SDRAM_BASE + 0x100000u)   /* 1-bpp images for the blitter */
#define FILEBUF         (SDRAM_BASE + 0x180000u)   /* MP3 read buffer */
#define FILEBUF_SIZE    (256u * 1024u)
#define DIRCACHE        (SDRAM_BASE + 0x200000u)   /* directory entries */
#define HEAP            (SDRAM_BASE + 0x300000u)
#define XCODE           (SDRAM_BASE + 0x400000u)   /* firmware loaded from NANOMP3.BIN (link.ld) */

#define SYS_BASE        0x20000000u
#define SYS_ID          (SYS_BASE + 0x00)
#define SYS_VERSION     (SYS_BASE + 0x04)
#define SYS_CTRL        (SYS_BASE + 0x08)
#define SYS_CYCLE_LO    (SYS_BASE + 0x0C)
#define SYS_CYCLE_HI    (SYS_BASE + 0x10)
#define SYS_MS          (SYS_BASE + 0x14)
#define SYS_CLKMON44    (SYS_BASE + 0x20)
#define SYS_CLKMON48    (SYS_BASE + 0x24)
#define SYS_BUSERR      (SYS_BASE + 0x28)

#define UART_BASE       0x21000000u
#define UART_DATA       (UART_BASE + 0x00)
#define UART_STATUS     (UART_BASE + 0x04)
#define UART_DIV        (UART_BASE + 0x08)

#define SD_BASE         0x22000000u
#define SD_CTRL         (SD_BASE + 0x00)
#define SD_DIV          (SD_BASE + 0x04)
#define SD_DATA         (SD_BASE + 0x08)
#define SD_BLK          (SD_BASE + 0x0C)
#define SD_STATUS       (SD_BASE + 0x10)
#define SD_TIMEOUT      (SD_BASE + 0x14)
#define SD_BUF          (SD_BASE + 0x400)

#define GPIO_BASE       0x23000000u
#define GPIO_KEYS       (GPIO_BASE + 0x00)
#define GPIO_KEY_EV     (GPIO_BASE + 0x04)
#define GPIO_ENC        (GPIO_BASE + 0x08)
#define GPIO_LED        (GPIO_BASE + 0x0C)
#define GPIO_RGB        (GPIO_BASE + 0x10)
#define GPIO_CFG        (GPIO_BASE + 0x14)

#define DISP_BASE       0x24000000u
#define DISP_CTRL       (DISP_BASE + 0x000)
#define DISP_FB         (DISP_BASE + 0x004)
#define DISP_STATUS     (DISP_BASE + 0x008)
#define DISP_IRQ        (DISP_BASE + 0x00C)
#define DISP_SCROLL(r)  (DISP_BASE + 0x040 + 4 * (r))
#define DISP_PAL(i)     (DISP_BASE + 0x100 + 4 * (i))
#define DISP_VIS_POS    (DISP_BASE + 0x180)
#define DISP_VIS_SIZE   (DISP_BASE + 0x184)
#define DISP_VIS_BARS   (DISP_BASE + 0x188)
#define DISP_VIS_DECAY  (DISP_BASE + 0x18C)
#define DISP_VIS_OFF    (DISP_BASE + 0x190)
#define DISP_VIS_PEAKC  (DISP_BASE + 0x194)
#define DISP_GRAD(i)    (DISP_BASE + 0x200 + 4 * (i))
#define DISP_BLT_CMD    (DISP_BASE + 0x400)
#define DISP_BLT_DST    (DISP_BASE + 0x404)
#define DISP_BLT_SRC    (DISP_BASE + 0x408)
#define DISP_BLT_WH     (DISP_BASE + 0x40C)
#define DISP_BLT_COL    (DISP_BASE + 0x410)
#define DISP_BLT_STRIDE (DISP_BASE + 0x414)
#define DISP_BLT_RECIP  (DISP_BASE + 0x418)
#define DISP_TEXT(i)    (DISP_BASE + 0x1000 + 4 * (i))
#define DISP_FONT(i)    (DISP_BASE + 0x2000 + 4 * (i))

#define AUD_BASE        0x25000000u
#define AUD_CTRL        (AUD_BASE + 0x00)
#define AUD_VOL         (AUD_BASE + 0x04)
#define AUD_LEVEL       (AUD_BASE + 0x08)
#define AUD_SAMPLES     (AUD_BASE + 0x0C)
#define AUD_PEAK        (AUD_BASE + 0x10)
#define AUD_UNDERRUN    (AUD_BASE + 0x14)
#define AUD_NCO         (AUD_BASE + 0x18)
#define AUD_STATUS      (AUD_BASE + 0x1C)
#define AUD_PCM_W       (AUD_BASE + 0x20)
#define AUD_LOW_TH      (AUD_BASE + 0x24)
#define AUD_SKIP        (AUD_BASE + 0x28)

#define L3D_BASE        0x30000000u

static inline uint32_t ms_now(void) { return REG(SYS_MS); }
static inline uint32_t cycles(void) { return REG(SYS_CYCLE_LO); }
