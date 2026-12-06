#pragma once
#include <stdint.h>
enum { PG_NOW, PG_BROWSE, PG_EQ, PG_SYS, PG_COUNT };
extern const char *const page_names[PG_COUNT];
extern int gui_page_cur;
void gui_init(void);
void gui_page(int p);                 /* select and redraw a page */
void gui_frame(void);                 /* once per display frame */
void gui_input(uint32_t ev, int enc); /* key events (GPIO KEY_EV) and encoder steps */
void gui_track_changed(void);
void gui_refresh(void);              /* after a setting changed from the shell */
void gui_set_eq_preset(int p);
extern const char *const eq_preset_names[];
extern int gui_vis_style;             /* 0 bars, 1 segmented, 2 off */
