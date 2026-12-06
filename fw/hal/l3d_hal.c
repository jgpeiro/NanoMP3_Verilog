/* Memory-mapped access to L3D. */
#include "hw.h"
#include "l3d_hal.h"
#include "l3d_regs.h"

void l3d_wr(uint32_t off, uint32_t v) { REG(L3D_BASE + off) = v; }
void l3d_wr8(uint32_t off, uint8_t v) { *(volatile uint8_t *)(uintptr_t)(L3D_BASE + off) = v; }
uint32_t l3d_rd(uint32_t off) { return REG(L3D_BASE + off); }
void l3d_wait_spe_idle(void) { while (!(REG(L3D_BASE + L3D_STATUS) & (1u << 7))) ; }
