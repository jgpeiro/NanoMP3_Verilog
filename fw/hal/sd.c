#include "hw.h"
#include "sd.h"

sd_info_t sd_info;

static uint8_t xchg(uint8_t b)
{
    REG(SD_DATA) = b;
    uint32_t v;
    while ((v = REG(SD_DATA)) & 0x80000000u) ;
    return (uint8_t)v;
}
static void cs(int on) { REG(SD_CTRL) = (on ? 1u : 0u) | 2u; }

static uint8_t cmd(uint8_t c, uint32_t arg, uint8_t crc)
{
    xchg(0xFF);
    xchg(0x40 | c);
    xchg(arg >> 24); xchg(arg >> 16); xchg(arg >> 8); xchg(arg);
    xchg(crc);
    if (c == 12) xchg(0xFF);                       /* stuff byte after STOP_TRANSMISSION */
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && (r & 0x80); i++) r = xchg(0xFF);
    return r;
}
static uint8_t acmd(uint8_t c, uint32_t arg)
{
    cmd(55, 0, 0x65);
    return cmd(c, arg, 0x77);
}
static int wait_ready(uint32_t ms)
{
    uint32_t t0 = ms_now();
    while (xchg(0xFF) != 0xFF) if (ms_now() - t0 > ms) return -1;
    return 0;
}
/* read a 16-byte register (CID / CSD) after CMD9/CMD10 */
static int read_reg(uint8_t c, uint8_t *dst)
{
    if (cmd(c, 0, 0xFF) != 0) return -1;
    uint8_t t = 0xFF;
    for (int i = 0; i < 1000 && t == 0xFF; i++) t = xchg(0xFF);
    if (t != 0xFE) return -1;
    for (int i = 0; i < 16; i++) dst[i] = xchg(0xFF);
    xchg(0xFF); xchg(0xFF);
    return 0;
}

int sd_init(void)
{
    sd_info.present = 0;
    REG(SD_DIV) = 67;                              /* ~400 kHz */
    cs(0);
    for (int i = 0; i < 10; i++) xchg(0xFF);
    cs(1);
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && r != 0x01; i++) r = cmd(0, 0, 0x95);
    if (r != 0x01) { cs(0); return -1; }
    sd_info.v2 = 0;
    if (cmd(8, 0x1AA, 0x87) == 0x01) {
        uint8_t e[4];
        for (int i = 0; i < 4; i++) e[i] = xchg(0xFF);
        if (e[2] != 0x01 || e[3] != 0xAA) { cs(0); return -2; }
        sd_info.v2 = 1;
    }
    uint32_t t0 = ms_now();
    do {
        r = acmd(41, sd_info.v2 ? 0x40000000u : 0);
        if (ms_now() - t0 > 1000) { cs(0); return -3; }
    } while (r != 0);
    sd_info.sdhc = 0;
    if (sd_info.v2 && cmd(58, 0, 0xFF) == 0) {
        uint8_t ocr[4];
        for (int i = 0; i < 4; i++) ocr[i] = xchg(0xFF);
        sd_info.sdhc = (ocr[0] & 0x40) != 0;
    }
    if (!sd_info.sdhc) cmd(16, 512, 0xFF);
    REG(SD_DIV) = 1;                               /* 13.5 MHz */
    if (read_reg(10, sd_info.cid) || read_reg(9, sd_info.csd)) { cs(0); return -4; }
    const uint8_t *c = sd_info.csd;
    if ((c[0] >> 6) == 1) {                        /* CSD v2 */
        uint32_t csize = ((uint32_t)(c[7] & 0x3F) << 16) | ((uint32_t)c[8] << 8) | c[9];
        sd_info.sectors = (csize + 1) << 10;
    } else {
        uint32_t csize = ((uint32_t)(c[6] & 3) << 10) | ((uint32_t)c[7] << 2) | (c[8] >> 6);
        uint32_t mult = ((c[9] & 3) << 1) | (c[10] >> 7);
        uint32_t bl = c[5] & 15;
        sd_info.sectors = (csize + 1) << (mult + 2 + bl - 9);
    }
    sd_info.present = 1;
    return 0;
}

static void copy_out(uint8_t *dst)
{
    if (((uintptr_t)dst & 3) == 0) {
        uint32_t *d = (uint32_t *)dst;
        for (int i = 0; i < 128; i++) d[i] = REG(SD_BUF + 4 * i);
    } else {
        for (int i = 0; i < 128; i++) {
            uint32_t w = REG(SD_BUF + 4 * i);
            dst[4 * i] = w; dst[4 * i + 1] = w >> 8; dst[4 * i + 2] = w >> 16; dst[4 * i + 3] = w >> 24;
        }
    }
}
static int block(void)
{
    REG(SD_BLK) = 1;
    uint32_t s;
    while ((s = REG(SD_STATUS)) & 1) ;
    return (s & 0x0C) ? -1 : 0;                    /* token timeout or CRC error */
}

int sd_read(uint32_t sector, uint8_t *dst, uint32_t count)
{
    if (!sd_info.present) return -1;
    uint32_t a = sd_info.sdhc ? sector : sector * 512;
    int err = 0;
    if (count == 1) {
        if (cmd(17, a, 0xFF) != 0 || block()) err = -1;
        else copy_out(dst);
    } else {
        if (cmd(18, a, 0xFF) != 0) err = -1;
        else {
            for (uint32_t i = 0; i < count; i++) {
                if (block()) { err = -1; break; }
                copy_out(dst + 512 * i);
            }
            cmd(12, 0, 0xFF);
            wait_ready(500);
        }
    }
    sd_info.reads += count;
    if (err) sd_info.errors++;
    return err;
}
