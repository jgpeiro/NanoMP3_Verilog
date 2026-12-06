/* FatFs disk layer on the SD card driver (read-only). */
#include "ff.h"
#include "diskio.h"
#include "../hal/sd.h"

static DSTATUS st = STA_NOINIT;

DSTATUS disk_status(BYTE pdrv) { return pdrv ? STA_NOINIT : st; }
DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv) return STA_NOINIT;
    if (!(st & STA_NOINIT)) return st;
    st = sd_init() == 0 ? 0 : STA_NOINIT;
    return st;
}
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv || (st & STA_NOINIT)) return RES_NOTRDY;
    for (int tries = 0; tries < 3; tries++)
        if (sd_read(sector, buff, count) == 0) return RES_OK;
    return RES_ERROR;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    if (pdrv) return RES_PARERR;
    if (cmd == CTRL_SYNC) return RES_OK;
    if (cmd == GET_SECTOR_COUNT) { *(LBA_t *)buff = sd_info.sectors; return RES_OK; }
    if (cmd == GET_SECTOR_SIZE) { *(WORD *)buff = 512; return RES_OK; }
    return RES_PARERR;
}
void disk_reset(void) { st = STA_NOINIT; }
