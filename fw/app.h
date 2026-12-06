/* Application glue shared by the GUI, the shell and the player. */
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t l3d_pm, spe_pm, syn_pm, cpu_pm;   /* loads in per mille over the last second */
} app_stats_t;
extern app_stats_t app_stats;
extern int app_events_on;

void app_event(const char *fmt, ...);          /* "! ..." line (deferred while a command runs) */
int  app_play(int idx);                         /* 0 or ERR code */
int  app_next(int manual);
int  app_prev(void);
void app_toggle_pause(void);
void app_stats_reset(void);
void shell_poll(void);
void shell_flush_events(void);
extern int shell_busy;
