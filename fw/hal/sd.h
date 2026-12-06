/* SD card in SPI mode on the sd_spi block engine. */
#pragma once
#include <stdint.h>
typedef struct {
    uint8_t present, sdhc, v2;
    uint8_t cid[16], csd[16];
    uint32_t sectors;
    uint32_t reads, errors;
} sd_info_t;
extern sd_info_t sd_info;
int sd_init(void);                                        /* 0 = OK */
int sd_read(uint32_t sector, uint8_t *dst, uint32_t count);  /* 0 = OK */
