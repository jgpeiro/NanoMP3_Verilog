/* Access to L3D for the MP3 front end. On the SoC these are memory-mapped (hal/l3d_hal.c);
 * on the PC (tools/native) they drive the C model and can record a bus trace. */
#pragma once
#include <stdint.h>

void l3d_wr(uint32_t off, uint32_t v);
void l3d_wr8(uint32_t off, uint8_t v);
uint32_t l3d_rd(uint32_t off);
void l3d_wait_spe_idle(void);      /* command FIFO empty and SPE idle */
