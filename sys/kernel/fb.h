#ifndef FB_H
#define FB_H

#include <stdint.h>

void fb_init(void);
int fb_set_mode(uint32_t width, uint32_t height);
int fb_set_canvas_mode(uint32_t width, uint32_t height);
void fb_draw_char(int x, int y, char c, uint8_t color);
void fb_draw_char_transparent(int x, int y, char c, uint8_t color);
void fb_draw_char_box(int x0, int y0, int x1, int y1, uint32_t c, uint8_t color);
void fb_draw_char_box_transparent(int x0, int y0, int x1, int y1, uint32_t c, uint8_t color);
int  fb_is_available(void);
uint32_t fb_get_width(void);
uint32_t fb_get_height(void);
void fb_clear(uint32_t color);
void fb_draw_image(int x, int y, const uint16_t* data, int width, int height);
void fb_draw_image_transparent(int x, int y, const uint16_t* data, int width, int height);
/* Textured rectangles and wall columns (RGB565 source, 32-bpp framebuffer). */
void fb_draw_tex_rect(int x, int y, int w, int h,
                      const uint16_t* tex, int tw, int th);
void fb_draw_tex_column(int x, int y, int h,
                        const uint16_t* tex, int u, int shade);
void fb_draw_tex_column_w(int x, int y, int w, int h,
                          const uint16_t* tex, int u, int shade);
void fb_draw_wallpaper(void);
void fb_draw_rect(int x, int y, int w, int h, uint32_t color);
void fb_draw_gradient(int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void fb_draw_rgrad(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom);
void fb_draw_glass(int x, int y, int w, int h, int r, uint32_t color, int alpha);
void fb_draw_orb(int cx, int cy, int r, uint32_t color);
void fb_draw_ellipse(int x, int y, int w, int h, uint32_t c1, uint32_t c2, int alpha);
void fb_draw_bubble(int cx, int cy, int r, int alpha);
void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color);
void fb_draw_frame(int x, int y, int w, int h, uint32_t color);
void fb_draw_cube_default(uint32_t color);
void fb_draw_cube(int x, int y, int size, uint32_t color);

/* 3D / geometry primitives */
int fb_sin_deg(int deg); /* sin(deg) * 256 */
int fb_cos_deg(int deg); /* cos(deg) * 256 */
void fb_draw_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color);
void fb_draw_line3d(int x0, int y0, int z0, int x1, int y1, int z1,
                    int cx, int cy, int scale, uint32_t color);
void fb_draw_cube3d(int cx, int cy, int size, int rx, int ry,
                    int depth, uint32_t color);
void fb_draw_pyramid3d(int cx, int cy, int size, int rx, int ry,
                       int depth, uint32_t color);

void fb_draw_window(int x, int y, int w, int h, uint32_t color, const char* title);
void fb_draw_text(int x, int y, const char* text, uint32_t color);
void fb_draw_int(int x, int y, int value, uint32_t color);
void fb_set_backbuffer_enabled(int enabled);
void fb_backbuffer_begin(void);
void fb_backbuffer_end(void);
void fb_present(void);
void fb_draw_cursor(int x, int y);
void fb_cursor_draw_back(int x, int y);
void fb_hide_cursor(void);
void fb_set_mouse_visible(int visible);
void fb_set_program_mouse(int visible);
int fb_mouse_visible(void);
int  fb_subsurface_begin(int x, int y, int w, int h);
void fb_subsurface_present(void);
void fb_subsurface_end(void);
unsigned long long fb_get_present_us(void);
int fb_read_rgb(int x, int y, unsigned int w, unsigned int h, uint8_t* rgb);

void fb_set_white_arrow(int on);
void fb_virtual_enter(uint32_t* pixels, uint32_t w, uint32_t h);
void fb_virtual_target(uint32_t* pixels, uint32_t w, uint32_t h);
void fb_virtual_leave(void);
void fb_blit_surface(const uint32_t* src, int sw, int sh, int x, int y, int w, int h);
void fb_present_rect(int x, int y, int w, int h);

#endif