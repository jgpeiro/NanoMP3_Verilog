/* Audio output (AUD): clock family and divider per sample rate, volume, start/stop. */
#pragma once
#include <stdint.h>

#define AUD_RUN     (1u << 0)
#define AUD_FLUSH   (1u << 1)
#define AUD_PAEN    (1u << 2)
#define AUD_MUTE    (1u << 3)
#define AUD_MONO    (1u << 4)
#define AUD_SRC_CPU (1u << 16)
#define AUD_FAM44   0u          /* pin 11, 22.5792 MHz */
#define AUD_FAM48   1u          /* pin 13, 24.576 MHz */
#define AUD_FAMNCO  2u          /* clk_sys with the NCO (fallback when the MS5351 is silent) */

typedef struct {
    uint32_t hz;
    uint8_t fam, half;          /* chosen clock family and BCK half period */
    uint8_t force_nco;
    uint8_t vol;                /* 0..31 */
    uint8_t running;
} aud_state_t;
extern aud_state_t aud;

void aud_init(void);
void aud_config(uint32_t hz);   /* stops the output, flushes, selects the clock for hz */
void aud_start(void);           /* RUN + PA_EN, unmuted */
void aud_pause(int on);
void aud_stop(void);
void aud_set_vol(int v);
uint32_t aud_level(void);
void aud_source_cpu(int on);
