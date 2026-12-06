#pragma once
#include "hw.h"
#define KEY_S1  1u
#define KEY_S2  2u
#define KEY_ENC 4u
static inline uint32_t gpio_events(void)
{
    uint32_t e = REG(GPIO_KEY_EV);
    if (e) REG(GPIO_KEY_EV) = e;          /* W1C */
    return e;                             /* [2:0] press, [10:8] release, [18:16] long */
}
static inline int gpio_encoder(void) { return (int32_t)REG(GPIO_ENC); }
static inline void gpio_led(uint32_t m) { REG(GPIO_LED) = m; }
