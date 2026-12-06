#include "hw.h"
#include "aud.h"

aud_state_t aud;
static uint16_t voltab[32];
static uint32_t ctrl;

static void wr_ctrl(uint32_t v) { ctrl = v & ~AUD_FLUSH; REG(AUD_CTRL) = v; }

void aud_init(void)
{
    uint32_t g = 32768;                                                         /* 31 = unity gain */
    for (int i = 31; i >= 1; i--) { voltab[i] = g; g = (g * 27554u) >> 15; }   /* -1.5 dB per step */
    voltab[0] = 0;
    aud.vol = 24;
    ctrl = 0;
    wr_ctrl(AUD_FLUSH);
    aud_set_vol(aud.vol);
}

/* 128 * fs * 2^32 / CLK_HZ without 64-bit division */
static uint32_t nco_inc(uint32_t hz)
{
    uint32_t r = 128u * hz, q = 0;
    for (int i = 0; i < 32; i++) {
        r <<= 1; q <<= 1;
        if (r >= CLK_HZ) { r -= CLK_HZ; q |= 1; }
    }
    return q;
}

void aud_config(uint32_t hz)
{
    static const uint32_t rates[9] = { 44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000 };
    static const uint8_t fams[9] = { 0, 1, 1, 0, 1, 1, 0, 1, 1 };
    static const uint8_t halves[9] = { 4, 4, 6, 8, 8, 12, 16, 16, 24 };
    int k = 0;
    for (int i = 0; i < 9; i++) if (rates[i] == hz) k = i;
    aud.hz = hz;
    aud.fam = fams[k];
    aud.half = halves[k];
    uint32_t mon = REG(aud.fam ? SYS_CLKMON48 : SYS_CLKMON44);
    uint32_t want = aud.fam ? 24576 : 22579;
    if (aud.force_nco || mon < want - want / 50 || mon > want + want / 50) {
        aud.fam = AUD_FAMNCO;
        aud.half = 1;
        REG(AUD_NCO) = nco_inc(hz);
    }
    aud.running = 0;
    wr_ctrl((ctrl & AUD_SRC_CPU) | AUD_FLUSH | ((uint32_t)aud.fam << 8) | ((uint32_t)aud.half << 10));
}

void aud_start(void)
{
    aud.running = 1;
    wr_ctrl((ctrl & ~AUD_MUTE) | AUD_RUN | AUD_PAEN);
}
void aud_pause(int on)
{
    if (on) {
        wr_ctrl(ctrl | AUD_MUTE);
        uint32_t t = ms_now(); while (ms_now() - t < 3) ;     /* volume ramp to 0 */
        wr_ctrl(ctrl & ~AUD_RUN);
    } else wr_ctrl((ctrl | AUD_RUN) & ~AUD_MUTE);
}
void aud_stop(void)
{
    aud.running = 0;
    wr_ctrl((ctrl & ~AUD_RUN) | AUD_FLUSH);
}
void aud_set_vol(int v)
{
    if (v < 0) v = 0;
    if (v > 31) v = 31;
    aud.vol = v;
    REG(AUD_VOL) = voltab[v] | ((uint32_t)voltab[v] << 16);
}
uint32_t aud_level(void) { return REG(AUD_LEVEL); }
void aud_source_cpu(int on) { wr_ctrl(on ? (ctrl | AUD_SRC_CPU | AUD_FLUSH) : ((ctrl & ~AUD_SRC_CPU) | AUD_FLUSH)); }
