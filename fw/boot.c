/* Boot loader (on-chip RAM): brings up the SD card, finds NANOMP3.BIN in the root folder of the
 * first FAT16/FAT32 partition with a minimal FAT reader, loads it into SDRAM at XCODE, checks
 * its header against this RAM image's build ID and jumps to main(). The bitstream therefore only
 * carries the boot loader and the time-critical code; the rest of the firmware is a file. */
#include "hal/hw.h"
#include "hal/sd.h"
#include "hal/uart.h"
#include "lib.h"

extern char __xram_start[], __xram_end[], __ro_end[];
int main(void);

#define SEC ((uint8_t *)(uintptr_t)(HEAP + 0x80000))           /* sector buffer in SDRAM */
static uint32_t fat_lba, data_lba, root_clus, root_lba, root_secs, fat_cached = ~0u;
static uint8_t spc, fat32;

static uint32_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | (rd16(p + 2) << 16); }

static int sec(uint32_t lba) { return sd_read(lba, SEC, 1); }

static uint32_t next_clus(uint32_t c)
{
    uint32_t off = c * (fat32 ? 4 : 2), s = fat_lba + off / 512;
    if (s != fat_cached) { if (sec(s)) return 0x0FFFFFFF; fat_cached = s; }
    return fat32 ? rd32(SEC + off % 512) & 0x0FFFFFFF : rd16(SEC + off % 512);
}
static uint32_t clus_lba(uint32_t c) { return data_lba + (c - 2) * spc; }
static int eoc(uint32_t c) { return c < 2 || c >= (fat32 ? 0x0FFFFFF8u : 0xFFF8u); }

static int mount(void)
{
    uint32_t base = 0;
    if (sec(0)) return -1;
    if (rd16(SEC + 510) != 0xAA55) return -2;
    if (!(SEC[0] == 0xEB || SEC[0] == 0xE9) || rd16(SEC + 11) != 512) {    /* MBR: first partition */
        base = rd32(SEC + 0x1C6);
        if (sec(base) || rd16(SEC + 11) != 512) return -3;
    }
    spc = SEC[13];
    uint32_t rsvd = rd16(SEC + 14), nfat = SEC[16], nroot = rd16(SEC + 17);
    uint32_t fsz = rd16(SEC + 22) ? rd16(SEC + 22) : rd32(SEC + 36);
    fat32 = rd16(SEC + 22) == 0;
    fat_lba = base + rsvd;
    root_lba = fat_lba + nfat * fsz;
    root_secs = (nroot * 32 + 511) / 512;
    data_lba = root_lba + root_secs;
    root_clus = fat32 ? rd32(SEC + 44) : 0;
    fat_cached = ~0u;
    return 0;
}

/* first cluster and size of NANOMP3.BIN in the root folder */
static int find(uint32_t *clus, uint32_t *size)
{
    static const char name[11] = { 'N', 'A', 'N', 'O', 'M', 'P', '3', ' ', 'B', 'I', 'N' };
    uint32_t c = root_clus, s = 0, lba;
    for (uint32_t k = 0;; k++) {
        if (fat32) {
            if (k && k % spc == 0) { c = next_clus(c); if (eoc(c)) return -1; }
            lba = clus_lba(c) + k % spc;
        } else {
            if (k >= root_secs) return -1;
            lba = root_lba + k;
        }
        if (sec(lba)) return -2;
        fat_cached = ~0u;
        for (s = 0; s < 512; s += 32) {
            const uint8_t *e = SEC + s;
            if (e[0] == 0) return -1;
            if (e[0] == 0xE5 || (e[11] & 0x18)) continue;
            if (!memcmp(e, name, 11)) {
                *clus = rd16(e + 26) | (fat32 ? rd16(e + 20) << 16 : 0);
                *size = rd32(e + 28);
                return 0;
            }
        }
    }
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = ~0u;
    __asm__ volatile ("" : "+r"(p));         /* p may be 0: the RAM image starts at address 0 */
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1));
    }
    return ~c;
}

/* NANOMP3.BIN: "NMP3", CRC-32 of this RAM image's code and constants (so the file only runs with
 * the bitstream of the same build), payload bytes, CRC-32 of the payload, then the payload */
static int load(void)
{
    uint32_t c, size;
    if (sd_init()) return 1;
    if (mount()) return 2;
    if (find(&c, &size)) return 3;
    uint8_t *dst = (uint8_t *)(uintptr_t)(XCODE - 512);       /* the header sector lands below XCODE */
    uint32_t need = (size + 511) / 512, got = 0;
    while (got < need) {
        if (eoc(c)) return 4;
        uint32_t n = need - got < spc ? need - got : spc;
        if (sd_read(clus_lba(c), dst + 512 * got, n)) return 5;
        got += n;
        c = next_clus(c);
    }
    const uint32_t *h = (const uint32_t *)(uintptr_t)(XCODE - 512);
    if (h[0] != 0x33504D4E) return 6;
    if (h[1] != crc32(0, (uint32_t)(uintptr_t)__ro_end)) return 7;
    if (h[2] != (uint32_t)(__xram_end - __xram_start) || size < 512 + h[2]) return 8;
    if (crc32((const uint8_t *)(uintptr_t)XCODE, h[2]) != h[3]) return 9;
    return 0;
}

void boot(void)
{
    static const char *const msg[10] = { "", "no SD card", "no FAT file system", "NANOMP3.BIN not found",
        "file truncated", "read error", "not a NanoMP3 image", "image from another build", "bad size", "bad CRC" };
    uart_puts("\nNanoMP3 boot\n");
    for (;;) {
        int e = load();
        if (!e) { main(); }
        uart_puts("boot: ");
        uart_puts(msg[e]);
        printf(" (%02x %02x %02x %02x .. %02x %02x)", SEC[0], SEC[1], SEC[2], SEC[3], SEC[510], SEC[511]);
        uart_puts(", retrying\n");
        REG(GPIO_LED) = 0x3F;
        uint32_t t = ms_now();
        while (ms_now() - t < 2000) ;
        REG(GPIO_LED) = 0;
    }
}
