#ifndef NWOS_THEME_H
#define NWOS_THEME_H

#include <stdint.h>

#define THEME_DEFAULT 0
#define THEME_FURRY   1

#define THEME_FURRY_IMAGE "/sys/images/boykisser.jpg"

#define THEME_LOGO_COLS  20
#define THEME_LOGO_ROWS  15
#define THEME_LOGO_FIRST 0xE000u
#define THEME_LOGO_LAST  (THEME_LOGO_FIRST + THEME_LOGO_COLS * THEME_LOGO_ROWS - 1u)

extern int cfg_theme;

int theme_furry_active(void);
void theme_logo_fit(int max_w, int max_h, int* w, int* h);
void theme_logo_draw(int x, int y, int w, int h);
void theme_logo_draw_cell(int x0, int y0, int x1, int y1, unsigned int code);
void theme_command(const char* args);

#endif
