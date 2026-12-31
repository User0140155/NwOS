#include "fb.h"
#include "char_symbol.h"
#include "font8x8_cyrillic.h"
#include "wallpaper_data.h"
#include "image/img_decoder.h"
#include "utf8.h"
#include "memory/mmu.h"
#include "desk/desk.h"

#define NW_IMAGE_TRANSPARENT_VALUE NW_IMAGE_TRANSPARENT

extern uint32_t multiboot_info_ptr;

static uint32_t* fb_addr = 0;
static uint32_t fb_width = 0;
static uint32_t fb_height = 0;
static uint32_t fb_pitch = 0;
static uint32_t* fb_hw_addr = 0;
static uint32_t fb_hw_width = 0;
static uint32_t fb_hw_height = 0;
static uint32_t fb_hw_pitch = 0;
static int fb_bpp = 0;
static uint8_t fb_type = 0;
static uint8_t fb_red_pos = 16, fb_red_size = 8;
static uint8_t fb_green_pos = 8, fb_green_size = 8;
static uint8_t fb_blue_pos = 0, fb_blue_size = 8;

#define FB_BACKBUFFER_WIDTH  1280
#define FB_BACKBUFFER_HEIGHT 720

static uint32_t fb_backbuffer_pixels[FB_BACKBUFFER_WIDTH * FB_BACKBUFFER_HEIGHT];
static uint32_t fb_subsurface_pixels[FB_BACKBUFFER_WIDTH * FB_BACKBUFFER_HEIGHT];
static uint32_t* fb_physical = 0;
static uint32_t fb_physical_pitch = 0;
static int fb_back_active = 0;
static int fb_back_enabled = 1;
static unsigned long long fb_present_us = 0;

static int fb_sub_active = 0;
static int fb_sub_dx = 0;
static int fb_sub_dy = 0;
static int fb_sub_dw = 0;
static int fb_sub_dh = 0;
static uint32_t* fb_sub_saved_addr = 0;
static uint32_t fb_sub_saved_pitch = 0;
static uint32_t fb_sub_saved_width = 0;
static uint32_t fb_sub_saved_height = 0;
static int fb_sub_saved_back_active = 0;

#define FB_CURSOR_SRC_WIDTH  11
#define FB_CURSOR_SRC_HEIGHT 18
#define FB_CURSOR_SCALE      2
#define FB_CURSOR_HOT_X      1     /* the tip of the arrow */
#define FB_CURSOR_HOT_Y      2
#define FB_CURSOR_SAVE_LIMIT 64
static uint32_t fb_cursor_save[FB_CURSOR_SAVE_LIMIT * FB_CURSOR_SAVE_LIMIT];
static int fb_cursor_save_x = 0;
static int fb_cursor_save_y = 0;
static int fb_cursor_save_w = 0;
static int fb_cursor_save_h = 0;
static int fb_cursor_valid = 0;
static int fb_cursor_enabled = 0;
static int fb_cursor_x = 0;
static int fb_cursor_y = 0;
static int fb_mouse_user = 1;
static int fb_mouse_program = 1;

/* Software cursor drawn straight into the backbuffer: no XOR overlay on the
   hardware framebuffer, so programs that present every frame never flicker. */
#define FB_SW_CURSOR_SCALE 2
#define FB_SW_CURSOR_W (FB_CURSOR_SRC_WIDTH * FB_SW_CURSOR_SCALE)
#define FB_SW_CURSOR_H (FB_CURSOR_SRC_HEIGHT * FB_SW_CURSOR_SCALE)
static uint32_t fb_sw_cursor_save[FB_CURSOR_SAVE_LIMIT * FB_CURSOR_SAVE_LIMIT];
static int fb_sw_cursor_valid = 0;
static int fb_sw_cursor_x0 = 0, fb_sw_cursor_y0 = 0;
static int fb_sw_cursor_x1 = 0, fb_sw_cursor_y1 = 0;

static void fb_cursor_restore(void);
static void fb_sw_cursor_restore(void);

/* NwDesk: while a window program runs, drawing goes into its own surface. */
static int fb_virtual = 0;
static int fb_white_arrow = 0;

/* Anything drawn straight to the screen must first lift the pointer, or the
   saved background would later overwrite the new pixels. */
static inline void fb_cursor_guard(int x0, int y0, int x1, int y1)
{
    if (fb_virtual) return;
    if (fb_cursor_valid && !fb_back_active &&
        x0 < fb_cursor_save_x + fb_cursor_save_w && x1 > fb_cursor_save_x &&
        y0 < fb_cursor_save_y + fb_cursor_save_h && y1 > fb_cursor_save_y)
        fb_cursor_restore();
    if (fb_sw_cursor_valid && fb_back_active &&
        x0 < fb_sw_cursor_x1 && x1 > fb_sw_cursor_x0 &&
        y0 < fb_sw_cursor_y1 && y1 > fb_sw_cursor_y0)
        fb_sw_cursor_restore();
}

static inline void fb_cursor_lift(void)
{
    if (fb_virtual) return;
    if (fb_cursor_valid && !fb_back_active)
        fb_cursor_restore();
    if (fb_sw_cursor_valid && fb_back_active)
        fb_sw_cursor_restore();
}

extern unsigned long long timer_us(void);

void fb_backbuffer_end(void);

static const uint8_t font8x8_basic[128][8] = {
    [' ']={0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    ['!']={0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00},
    ['"']={0x36,0x36,0x00,0x00,0x00,0x00,0x00,0x00},
    ['#']={0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00},
    ['$']={0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00},
    ['%']={0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00},
    ['&']={0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00},
    ['\'']={0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00},
    ['(']={0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00},
    [')']={0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00},
    ['*']={0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00},
    ['+']={0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00},
    [',']={0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06},
    ['-']={0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00},
    ['.']={0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00},
    ['/']={0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00},
    ['0']={0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00},
    ['1']={0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00},
    ['2']={0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00},
    ['3']={0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00},
    ['4']={0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00},
    ['5']={0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00},
    ['6']={0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00},
    ['7']={0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00},
    ['8']={0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00},
    ['9']={0x1E,0x33,0x33,0x3F,0x30,0x18,0x0E,0x00},
    [':']={0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00},
    [';']={0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06},
    ['<']={0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00},
    ['=']={0x00,0x00,0x3F,0x00,0x3F,0x00,0x00,0x00},
    ['>']={0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00},
    ['?']={0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00},
    ['@']={0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00},
    ['A']={0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00},
    ['B']={0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00},
    ['C']={0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00},
    ['D']={0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00},
    ['E']={0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00},
    ['F']={0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00},
    ['G']={0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00},
    ['H']={0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00},
    ['I']={0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
    ['J']={0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00},
    ['K']={0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00},
    ['L']={0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00},
    ['M']={0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00},
    ['N']={0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00},
    ['O']={0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00},
    ['P']={0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00},
    ['Q']={0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00},
    ['R']={0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00},
    ['S']={0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00},
    ['T']={0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
    ['U']={0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00},
    ['V']={0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00},
    ['W']={0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
    ['X']={0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00},
    ['Y']={0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00},
    ['Z']={0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00},
    ['[']={0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00},
    ['\\']={0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00},
    [']']={0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00},
    ['^']={0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00},
    ['_']={0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},
    ['`']={0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00},
    ['a']={0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00},
    ['b']={0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00},
    ['c']={0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00},
    ['d']={0x38,0x30,0x30,0x3e,0x33,0x33,0x6E,0x00},
    ['e']={0x00,0x00,0x1E,0x33,0x3f,0x03,0x1E,0x00},
    ['f']={0x1C,0x36,0x06,0x0f,0x06,0x06,0x0F,0x00},
    ['g']={0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F},
    ['h']={0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00},
    ['i']={0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00},
    ['j']={0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E},
    ['k']={0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00},
    ['l']={0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
    ['m']={0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00},
    ['n']={0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00},
    ['o']={0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00},
    ['p']={0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F},
    ['q']={0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78},
    ['r']={0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00},
    ['s']={0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00},
    ['t']={0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00},
    ['u']={0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00},
    ['v']={0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00},
    ['w']={0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00},
    ['x']={0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00},
    ['y']={0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F},
    ['z']={0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00},
    ['{']={0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00},
    ['|']={0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00},
    ['}']={0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00},
    ['~']={0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00},
};

static const uint8_t* fb_glyph_for(unsigned char c) {
    const uint8_t* symbol = char_symbol_glyph(c);

    if (symbol)
        return symbol;

    return font8x8_basic[c & 0x7F];
}

static const uint8_t* fb_glyph_for_cp(uint32_t cp) {
    if (cp >= 0x400u && cp < 0x500u) {
        const uint8_t* glyph = font8x8_cyrillic[cp - 0x400u];
        int blank = 1;
        for (int i = 0; i < 8; i++)
            if (glyph[i]) { blank = 0; break; }
        if (!blank)
            return glyph;
    }

    if (cp < 0x80u)
        return fb_glyph_for((unsigned char)cp);

    return font8x8_basic['?'];
}

static uint32_t vga_to_rgb(uint8_t color) {
    static const uint32_t pal[16] = {
        0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
        0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF
    };
    return pal[color & 0x0F];
}

static int fb_initialized = 0;

static uint32_t fb_pack_rgb(uint32_t rgb)
{
    uint32_t r = (rgb >> 16) & 0xFFu;
    uint32_t g = (rgb >> 8) & 0xFFu;
    uint32_t b = rgb & 0xFFu;

    if (fb_red_size == 8 && fb_green_size == 8 && fb_blue_size == 8)
        return (r << fb_red_pos) | (g << fb_green_pos) | (b << fb_blue_pos);

    {
        uint32_t rmax = (1u << fb_red_size) - 1u;
        uint32_t gmax = (1u << fb_green_size) - 1u;
        uint32_t bmax = (1u << fb_blue_size) - 1u;
        r = (r * rmax + 127u) / 255u;
        g = (g * gmax + 127u) / 255u;
        b = (b * bmax + 127u) / 255u;
    }
    return (r << fb_red_pos) | (g << fb_green_pos) | (b << fb_blue_pos);
}

void fb_init(void)
{
    if (fb_initialized || !multiboot_info_ptr)
        return;

    uint8_t* ptr = (uint8_t*)(uintptr_t)multiboot_info_ptr;
    uint32_t total_size = *(uint32_t*)ptr;
    if (total_size < 16)
        return;

    uint8_t* end = ptr + total_size;
    uint8_t* tag = ptr + 8;

    while (tag + 8 <= end) {
        uint32_t type = *(uint32_t*)tag;
        uint32_t size = *(uint32_t*)(tag + 4);

        if (size < 8 || size > (uint32_t)(end - tag))
            break;
        if (type == 0)
            break;

        if (type == 8 && size >= 38) {
            uint64_t addr = *(uint64_t*)(tag + 8);
            uint32_t pitch = *(uint32_t*)(tag + 16);
            uint32_t width = *(uint32_t*)(tag + 20);
            uint32_t height = *(uint32_t*)(tag + 24);
            uint8_t bpp = tag[28];
            uint8_t kind = tag[29];
            uint8_t red_pos = tag[32], red_size = tag[33];
            uint8_t green_pos = tag[34], green_size = tag[35];
            uint8_t blue_pos = tag[36], blue_size = tag[37];

            uint64_t bytes = (uint64_t)pitch * height;
            uint64_t row_bytes = (uint64_t)width * 4u;

            int address_mapped = addr != 0 &&
                addr < MMU_IDENTITY_MAP_LIMIT && bytes != 0 &&
                bytes <= MMU_IDENTITY_MAP_LIMIT - addr;
            int masks_valid = red_size && red_size <= 8 &&
                green_size && green_size <= 8 &&
                blue_size && blue_size <= 8 &&
                red_pos + red_size <= 32 &&
                green_pos + green_size <= 32 &&
                blue_pos + blue_size <= 32;

            if (kind == 1 && bpp == 32 && width && height &&
                pitch >= row_bytes && address_mapped && masks_valid) {
                mmu_mark_mmio_uncached(addr, bytes);

                fb_addr = (uint32_t*)(uintptr_t)addr;
                fb_pitch = pitch;
                fb_width = width;
                fb_height = height;
                fb_hw_addr = fb_addr;
                fb_hw_pitch = pitch;
                fb_hw_width = width;
                fb_hw_height = height;
                fb_bpp = bpp;
                fb_type = kind;
                fb_red_pos = red_pos;
                fb_red_size = red_size;
                fb_green_pos = green_pos;
                fb_green_size = green_size;
                fb_blue_pos = blue_pos;
                fb_blue_size = blue_size;
                fb_initialized = 1;
                return;
            }
        }

        tag += (size + 7u) & ~7u;
    }
}

int fb_set_mode(uint32_t width, uint32_t height)
{
    if (!fb_is_available() || !width || !height)
        return 0;

    return fb_hw_width == width && fb_hw_height == height;
}

int fb_set_canvas_mode(uint32_t width, uint32_t height)
{
    if (fb_virtual) return 1;
    if (!fb_is_available() || !width || !height || fb_back_active)
        return 0;

    if ((width > FB_BACKBUFFER_WIDTH || height > FB_BACKBUFFER_HEIGHT) &&
        (width != fb_hw_width || height != fb_hw_height))
        return 0;

    if (fb_cursor_valid) {
        for (int y = 0; y < fb_cursor_save_h; ++y) {
            uint32_t *dst = (uint32_t*)((uint8_t*)fb_hw_addr +
                (uint64_t)(fb_cursor_save_y + y) * fb_hw_pitch) + fb_cursor_save_x;
            for (int x = 0; x < fb_cursor_save_w; ++x)
                dst[x] = fb_cursor_save[y * fb_cursor_save_w + x];
        }
        fb_cursor_valid = 0;
    }

    fb_addr = fb_hw_addr;
    fb_pitch = fb_hw_pitch;
    fb_width = width;
    fb_height = height;
    return 1;
}

int fb_is_available(void)
{
    return fb_hw_addr != 0 && fb_bpp == 32 && fb_type == 1 &&
           fb_hw_width != 0 && fb_hw_height != 0 &&
           fb_hw_pitch >= fb_hw_width * 4u;
}

uint32_t fb_get_width(void)
{
    return fb_width;
}

uint32_t fb_get_height(void)
{
    return fb_height;
}

void fb_clear(uint32_t color) {
    if (!fb_addr) return;

    if (fb_virtual) {
    } else if (!fb_back_active) {
        fb_cursor_valid = 0;
        fb_cursor_enabled = 0;
    } else {
        fb_sw_cursor_restore();
    }

    color = fb_pack_rgb(color);

    for (uint32_t y = 0; y < fb_height; y++) {
        uint32_t* row = (uint32_t*)((uint8_t*)fb_addr + y * fb_pitch);
        for (uint32_t x = 0; x < fb_width; x++)
            row[x] = color;
    }
}

void fb_draw_char(int x, int y, char c, uint8_t color) {
    fb_cursor_guard(x * 8, y * 8, x * 8 + 8, y * 8 + 8);
    if (!fb_addr) return;
    
    int px_start = x * 8;
    int py_start = y * 8;
    
    uint32_t fg_rgb = fb_pack_rgb(vga_to_rgb(color & 0x0F));
    uint32_t bg_rgb = fb_pack_rgb(vga_to_rgb((color >> 4) & 0x0F));
    
    const uint8_t* glyph = fb_glyph_for((uint8_t)c);
    
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            int px = px_start + col;
            int py = py_start + row;
            if (px >= (int)fb_width || py >= (int)fb_height || px < 0 || py < 0) continue;
            
            uint32_t color_rgb = ((glyph[row] >> col) & 1) ? fg_rgb : bg_rgb;
            uint32_t* pixel = (uint32_t*)((uint8_t*)fb_addr + py * fb_pitch + px * 4);
            *pixel = color_rgb;
        }
    }
}

void fb_draw_char_transparent(int x, int y, char c, uint8_t color) {
    fb_cursor_guard(x * 8, y * 8, x * 8 + 8, y * 8 + 8);
    if (!fb_addr) return;

    int px_start = x * 8;
    int py_start = y * 8;

    uint32_t fg_rgb = fb_pack_rgb(vga_to_rgb(color & 0x0F));

    const uint8_t* glyph = fb_glyph_for((uint8_t)c);

    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (!((glyph[row] >> col) & 1)) continue;

            int px = px_start + col;
            int py = py_start + row;
            if (px >= (int)fb_width || py >= (int)fb_height || px < 0 || py < 0) continue;

            uint32_t* pixel = (uint32_t*)((uint8_t*)fb_addr + py * fb_pitch + px * 4);
            *pixel = fg_rgb;
        }
    }
}

static void fb_fill_rect(int x0, int y0, int x1, int y1, uint32_t rgb) {
    fb_cursor_guard(x0, y0, x1, y1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)fb_width) x1 = (int)fb_width;
    if (y1 > (int)fb_height) y1 = (int)fb_height;

    rgb = fb_pack_rgb(rgb);

    for (int y = y0; y < y1; y++) {
        uint32_t* row = (uint32_t*)((uint8_t*)fb_addr + y * fb_pitch);
        for (int x = x0; x < x1; x++)
            row[x] = rgb;
    }
}
static void fb_draw_char_box_fast_impl(
    int x0, int y0, int x1, int y1,
    uint32_t c, uint8_t color, int transparent)
{
    fb_cursor_guard(x0, y0, x1, y1);
    if (!fb_addr || x1 <= x0 || y1 <= y0)
        return;

    const int w = x1 - x0;
    const int h = y1 - y0;

    int clip_x0 = x0 < 0 ? 0 : x0;
    int clip_y0 = y0 < 0 ? 0 : y0;
    int clip_x1 = x1 > (int)fb_width ? (int)fb_width : x1;
    int clip_y1 = y1 > (int)fb_height ? (int)fb_height : y1;

    if (clip_x0 >= clip_x1 || clip_y0 >= clip_y1)
        return;

    const uint32_t fg = fb_pack_rgb(vga_to_rgb(color & 0x0F));
    const uint32_t bg = fb_pack_rgb(vga_to_rgb((color >> 4) & 0x0F));
    const uint8_t *glyph = fb_glyph_for_cp(c);

    uint64_t x_acc_start = (uint64_t)(clip_x0 - x0) * 8u;
    unsigned int sx_start = (unsigned int)(x_acc_start / (unsigned int)w);
    x_acc_start %= (unsigned int)w;

    for (int y = clip_y0; y < clip_y1; ++y) {
        const unsigned int sy =
            (unsigned int)(((uint64_t)(y - y0) * 8u) / (unsigned int)h);
        const uint8_t glyph_row = glyph[sy < 8u ? sy : 7u];
        uint32_t *dst = (uint32_t *)((uint8_t *)fb_addr + (uint64_t)y * fb_pitch);

        unsigned int sx = sx_start;
        uint64_t x_acc = x_acc_start;

        for (int x = clip_x0; x < clip_x1; ++x) {
            const int set = (glyph_row >> (sx < 8u ? sx : 7u)) & 1u;
            if (set)
                dst[x] = fg;
            else if (!transparent)
                dst[x] = bg;

            x_acc += 8u;
            while (x_acc >= (unsigned int)w) {
                x_acc -= (unsigned int)w;
                if (sx < 7u)
                    ++sx;
            }
        }
    }
}

void fb_draw_char_box(int x0, int y0, int x1, int y1, uint32_t c, uint8_t color)
{
    fb_draw_char_box_fast_impl(x0, y0, x1, y1, c, color, 0);
}
void fb_draw_char_box_transparent(int x0, int y0, int x1, int y1, uint32_t c, uint8_t color)
{
    fb_draw_char_box_fast_impl(x0, y0, x1, y1, c, color, 1);
}

void fb_draw_image(int x, int y, const uint16_t* data, int width, int height) {
    fb_cursor_lift();
    if (!fb_addr || !data || width <= 0 || height <= 0)
        return;

    for (int j = 0; j < height; ++j) {
        int py = y + j;
        if (py < 0 || py >= (int)fb_height)
            continue;

        const uint16_t *src_row = data + (uint64_t)(unsigned int)j * (unsigned int)width;
        uint32_t *dst_row = (uint32_t *)((uint8_t *)fb_addr + (uint64_t)(unsigned int)py * fb_pitch);

        for (int i = 0; i < width; ++i) {
            int px = x + i;
            if (px < 0 || px >= (int)fb_width)
                continue;

            uint16_t p = src_row[i];
            uint32_t r = (p >> 11) & 0x1Fu;
            uint32_t g = (p >> 5) & 0x3Fu;
            uint32_t b = p & 0x1Fu;
            uint32_t rgb = (((r << 3) | (r >> 2)) << 16) |
                           (((g << 2) | (g >> 4)) << 8) |
                           ((b << 3) | (b >> 2));
            dst_row[px] = fb_pack_rgb(rgb);
        }
    }
}

/* Draw an RGB565 image, skipping pixels marked as fully transparent. */
void fb_draw_image_transparent(int x, int y, const uint16_t* data, int width, int height) {
    fb_cursor_lift();
    if (!fb_addr || !data || width <= 0 || height <= 0)
        return;

    for (int j = 0; j < height; ++j) {
        int py = y + j;
        if (py < 0 || py >= (int)fb_height)
            continue;

        const uint16_t *src_row = data + (uint64_t)(unsigned int)j * (unsigned int)width;
        uint32_t *dst_row = (uint32_t *)((uint8_t *)fb_addr + (uint64_t)(unsigned int)py * fb_pitch);

        for (int i = 0; i < width; ++i) {
            int px = x + i;
            if (px < 0 || px >= (int)fb_width)
                continue;

            uint16_t p = src_row[i];
            if (p == NW_IMAGE_TRANSPARENT_VALUE)
                continue;

            uint32_t r = (p >> 11) & 0x1Fu;
            uint32_t g = (p >> 5) & 0x3Fu;
            uint32_t b = p & 0x1Fu;
            uint32_t rgb = (((r << 3) | (r >> 2)) << 16) |
                           (((g << 2) | (g >> 4)) << 8) |
                           ((b << 3) | (b >> 2));
            dst_row[px] = fb_pack_rgb(rgb);
        }
    }
}

/* Draw an RGB565 texture scaled into a rectangle. Used by NwDoom for
 * user-provided floor/grass pictures stored as .png/.jpg files. */
void fb_draw_tex_rect(int x, int y, int w, int h,
                      const uint16_t* tex, int tw, int th)
{
    if (!fb_addr || !tex || tw <= 0 || th <= 0 || w <= 0 || h <= 0)
        return;

    for (int j = 0; j < h; ++j)
    {
        int py = y + j;
        if (py < 0 || py >= (int)fb_height) continue;

        int sy = (uint64_t)j * (unsigned int)th / (unsigned int)h;
        const uint16_t* src_row = tex + (uint64_t)(unsigned int)sy * (unsigned int)tw;
        uint32_t* dst_row = (uint32_t*)((uint8_t*)fb_addr +
                                        (uint64_t)(unsigned int)py * fb_pitch);

        for (int i = 0; i < w; ++i)
        {
            int px = x + i;
            if (px < 0 || px >= (int)fb_width) continue;

            int sx = (uint64_t)i * (unsigned int)tw / (unsigned int)w;
            uint16_t p = src_row[sx];
            uint32_t r = (p >> 11) & 0x1Fu;
            uint32_t g = (p >> 5) & 0x3Fu;
            uint32_t b = p & 0x1Fu;
            uint32_t rgb = (((r << 3) | (r >> 2)) << 16) |
                           (((g << 2) | (g >> 4)) << 8) |
                           ((b << 3) | (b >> 2));
            dst_row[px] = fb_pack_rgb(rgb);
        }
    }
}

/* One vertical wall slice: texture column `u` stretched to `h` pixels,
 * optionally darkened by `shade` (0..256) for distance fog. */
void fb_draw_tex_column(int x, int y, int h,
                        const uint16_t* tex, int u, int shade)
{
    fb_draw_tex_column_w(x, y, 1, h, tex, u, shade);
}

/* Same as above, but repeats the column across `w` screen pixels. This is
 * what a raycaster wall slice needs: a single texel column is far too thin
 * and looks like a vertical line. */
void fb_draw_tex_column_w(int x, int y, int w, int h,
                          const uint16_t* tex, int u, int shade)
{
    if (!fb_addr || !tex || w <= 0 || h <= 0 || u < 0 || u >= 64)
        return;
    if (shade < 0) shade = 0;
    if (shade > 256) shade = 256;

    for (int j = 0; j < h; ++j)
    {
        int py = y + j;
        if (py < 0 || py >= (int)fb_height) continue;

        int sy = (uint64_t)j * 64u / (unsigned int)h;
        uint16_t p = tex[(uint64_t)(unsigned int)sy * 64u + (unsigned int)u];
        uint32_t r = (p >> 11) & 0x1Fu;
        uint32_t g = (p >> 5) & 0x3Fu;
        uint32_t b = p & 0x1Fu;

        r = (r * (unsigned int)shade) >> 8;
        g = (g * (unsigned int)shade) >> 8;
        b = (b * (unsigned int)shade) >> 8;

        uint32_t rgb = (((r << 3) | (r >> 2)) << 16) |
                       (((g << 2) | (g >> 4)) << 8) |
                       ((b << 3) | (b >> 2));
        uint32_t packed = fb_pack_rgb(rgb);
        uint32_t* dst_row = (uint32_t*)((uint8_t*)fb_addr +
                                        (uint64_t)(unsigned int)py * fb_pitch);

        for (int i = 0; i < w; ++i)
        {
            int px = x + i;
            if (px >= 0 && px < (int)fb_width) dst_row[px] = packed;
        }
    }
}

void fb_draw_wallpaper(void) {
    fb_cursor_lift();
#if WALLPAPER_PRESENT
    if (!fb_addr || !fb_width || !fb_height || !WALLPAPER_WIDTH || !WALLPAPER_HEIGHT)
        return;

    if (WALLPAPER_WIDTH == (int)fb_width && WALLPAPER_HEIGHT == (int)fb_height) {
        fb_draw_image(0, 0, wallpaper_pixels, WALLPAPER_WIDTH, WALLPAPER_HEIGHT);
        return;
    }

    uint32_t sy = 0;
    uint64_t y_rem = 0;

    for (uint32_t y = 0; y < fb_height; ++y) {
        uint32_t *dst_row = (uint32_t *)((uint8_t *)fb_addr + (uint64_t)y * fb_pitch);
        const uint16_t *src_row = wallpaper_pixels + (uint64_t)sy * WALLPAPER_WIDTH;
        uint32_t sx = 0;
        uint64_t x_rem = 0;

        for (uint32_t x = 0; x < fb_width; ++x) {
            uint16_t p = src_row[sx];
            uint32_t r = (p >> 11) & 0x1Fu;
            uint32_t g = (p >> 5) & 0x3Fu;
            uint32_t b = p & 0x1Fu;
            uint32_t rgb = (((r << 3) | (r >> 2)) << 16) |
                           (((g << 2) | (g >> 4)) << 8) |
                           ((b << 3) | (b >> 2));
            dst_row[x] = fb_pack_rgb(rgb);

            x_rem += WALLPAPER_WIDTH;
            while (x_rem >= fb_width) {
                x_rem -= fb_width;
                ++sx;
            }
        }

        y_rem += WALLPAPER_HEIGHT;
        while (y_rem >= fb_height) {
            y_rem -= fb_height;
            ++sy;
        }
    }
#endif
}


void fb_set_backbuffer_enabled(int enabled)
{
    fb_back_enabled = enabled;
}

void fb_backbuffer_begin(void) {
    if (fb_virtual) return;
    if (!fb_back_enabled || fb_back_active || !fb_addr)
        return;

    if (fb_width > FB_BACKBUFFER_WIDTH ||
        fb_height > FB_BACKBUFFER_HEIGHT)
        return;

    fb_physical = fb_hw_addr;
    fb_physical_pitch = fb_hw_pitch;
    fb_addr = fb_backbuffer_pixels;
    fb_pitch = fb_width * 4;
    fb_back_active = 1;
}

void fb_backbuffer_end(void) {
    if (fb_virtual) return;
    if (!fb_back_active)
        return;

    fb_addr = fb_physical;
    fb_pitch = fb_physical_pitch;
    fb_width = fb_hw_width;
    fb_height = fb_hw_height;
    fb_back_active = 0;
    fb_cursor_valid = 0;
    fb_sw_cursor_valid = 0;
}

int fb_subsurface_begin(int x, int y, int w, int h)
{
    if (fb_virtual) return 0;
    if (fb_sub_active || !fb_back_active || !fb_addr || w <= 0 || h <= 0)
        return 0;

    fb_sub_saved_addr = fb_addr;
    fb_sub_saved_pitch = fb_pitch;
    fb_sub_saved_width = fb_width;
    fb_sub_saved_height = fb_height;
    fb_sub_saved_back_active = fb_back_active;

    fb_sub_dx = x;
    fb_sub_dy = y;
    fb_sub_dw = w;
    fb_sub_dh = h;
    fb_sub_active = 1;

    fb_addr = fb_subsurface_pixels;
    fb_pitch = FB_BACKBUFFER_WIDTH * 4u;
    fb_width = FB_BACKBUFFER_WIDTH;
    fb_height = FB_BACKBUFFER_HEIGHT;

    for (uint32_t py = 0; py < fb_height; ++py) {
        uint32_t* row = (uint32_t*)((uint8_t*)fb_addr + (uint64_t)py * fb_pitch);
        for (uint32_t px = 0; px < fb_width; ++px)
            row[px] = fb_pack_rgb(0x000000);
    }

    return 1;
}

void fb_subsurface_present(void)
{
    if (!fb_sub_active || !fb_sub_saved_addr)
        return;

    int dst_x0 = fb_sub_dx;
    int dst_y0 = fb_sub_dy;
    int dst_x1 = dst_x0 + fb_sub_dw;
    int dst_y1 = dst_y0 + fb_sub_dh;

    if (dst_x0 < 0) dst_x0 = 0;
    if (dst_y0 < 0) dst_y0 = 0;
    if (dst_x1 > (int)fb_sub_saved_width) dst_x1 = (int)fb_sub_saved_width;
    if (dst_y1 > (int)fb_sub_saved_height) dst_y1 = (int)fb_sub_saved_height;
    if (dst_x1 <= dst_x0 || dst_y1 <= dst_y0)
        return;

    int w = dst_x1 - dst_x0;
    int h = dst_y1 - dst_y0;

    for (int dy = 0; dy < h; ++dy) {
        int sy = (int)(((int64_t)(dy + (dst_y0 - fb_sub_dy)) *
                        FB_BACKBUFFER_HEIGHT) / fb_sub_dh);
        if (sy < 0) sy = 0;
        if (sy >= FB_BACKBUFFER_HEIGHT) sy = FB_BACKBUFFER_HEIGHT - 1;
        uint32_t* src = (uint32_t*)((uint8_t*)fb_subsurface_pixels +
            (uint64_t)sy * (FB_BACKBUFFER_WIDTH * 4u));
        uint32_t* dst = (uint32_t*)((uint8_t*)fb_sub_saved_addr +
            (uint64_t)(dst_y0 + dy) * fb_sub_saved_pitch) + dst_x0;

        for (int dx = 0; dx < w; ++dx) {
            int sx = (int)(((int64_t)(dx + (dst_x0 - fb_sub_dx)) *
                            FB_BACKBUFFER_WIDTH) / fb_sub_dw);
            if (sx < 0) sx = 0;
            if (sx >= FB_BACKBUFFER_WIDTH) sx = FB_BACKBUFFER_WIDTH - 1;
            dst[dx] = src[sx];
        }
    }

    fb_addr = fb_sub_saved_addr;
    fb_pitch = fb_sub_saved_pitch;
    fb_width = fb_sub_saved_width;
    fb_height = fb_sub_saved_height;
    fb_back_active = fb_sub_saved_back_active;

    fb_present();

    fb_addr = fb_subsurface_pixels;
    fb_pitch = FB_BACKBUFFER_WIDTH * 4u;
    fb_width = FB_BACKBUFFER_WIDTH;
    fb_height = FB_BACKBUFFER_HEIGHT;
}

void fb_subsurface_end(void)
{
    if (!fb_sub_active)
        return;

    fb_addr = fb_sub_saved_addr;
    fb_pitch = fb_sub_saved_pitch;
    fb_width = fb_sub_saved_width;
    fb_height = fb_sub_saved_height;
    fb_back_active = fb_sub_saved_back_active;
    fb_sub_active = 0;
}

unsigned long long fb_get_present_us(void) {
    return fb_present_us;
}

/* Read a rectangle of the currently active framebuffer surface into packed
 * top-down RGB888. Used by image encoders (Paint save). */
int fb_read_rgb(int x, int y, unsigned int w, unsigned int h, uint8_t* rgb)
{
    if (!fb_addr || !w || !h || !rgb)
        return 0;

    fb_cursor_lift();   /* saved pictures must not contain the mouse pointer */
    if (x < 0 || y < 0 || w > fb_width || h > fb_height)
        return 0;
    if ((unsigned int)x + w > fb_width || (unsigned int)y + h > fb_height)
        return 0;

    uint32_t rmax = fb_red_size ? ((1u << fb_red_size) - 1u) : 0u;
    uint32_t gmax = fb_green_size ? ((1u << fb_green_size) - 1u) : 0u;
    uint32_t bmax = fb_blue_size ? ((1u << fb_blue_size) - 1u) : 0u;

    for (unsigned int py = 0; py < h; ++py)
    {
        const uint32_t* row = (const uint32_t*)((const uint8_t*)fb_addr +
            (uint64_t)((unsigned int)y + py) * fb_pitch) + (unsigned int)x;
        uint8_t* dst = rgb + (size_t)py * w * 3u;

        for (unsigned int px = 0; px < w; ++px)
        {
            uint32_t p = row[px];
            uint32_t r = (p >> fb_red_pos) & rmax;
            uint32_t g = (p >> fb_green_pos) & gmax;
            uint32_t b = (p >> fb_blue_pos) & bmax;

            if (fb_red_size != 8)
                r = (r * 255u + rmax / 2u) / rmax;
            if (fb_green_size != 8)
                g = (g * 255u + gmax / 2u) / gmax;
            if (fb_blue_size != 8)
                b = (b * 255u + bmax / 2u) / bmax;

            dst[px * 3u]     = (uint8_t)r;
            dst[px * 3u + 1u] = (uint8_t)g;
            dst[px * 3u + 2u] = (uint8_t)b;
        }
    }
    return 1;
}

static int fb_floor_mul_div(int value, uint32_t mul, uint32_t div)
{
    int64_t n = (int64_t)value * (int64_t)mul;
    int64_t d = (int64_t)div;
    int64_t q = n / d;
    int64_t r = n % d;
    if (r < 0) --q;
    return (int)q;
}

static int fb_ceil_mul_div(int value, uint32_t mul, uint32_t div)
{
    return -fb_floor_mul_div(-value, mul, div);
}

/* Mouse pointer: drawn by inverting whatever is under it. */
static const uint8_t cursor_shape[FB_CURSOR_SRC_HEIGHT][FB_CURSOR_SRC_WIDTH] = {
    {0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0},
    {0,1,1,1,1,1,0,0,0,0,0},
    {0,1,1,0,0,0,0,0,0,0,0},
    {0,1,0,1,0,0,0,0,0,0,0},
    {0,1,0,0,1,0,0,0,0,0,0},
    {0,1,0,0,0,1,0,0,0,0,0},
    {0,0,0,0,0,0,1,0,0,0,0},
    {0,0,0,0,0,0,0,1,0,0,0},
    {0,0,0,0,0,0,0,0,1,0,0},
    {0,0,0,0,0,0,0,0,0,1,0},
    {0,0,0,0,0,0,0,0,0,0,1},
};

/* The Windows 98 arrow: 1 = black outline, 2 = white. */
static const char* const fb_arrow98[19] = {
    "1", "11", "121", "1221", "12221", "122221", "1222221", "12222221",
    "122222221", "1222222221", "12222211111", "1221221", "121 1221",
    "11  1221", "1    1221", "     1221", "      1221", "      1221", "       11"
};
#define FB_ARROW_W 11
#define FB_ARROW_H 19

static int fb_arrow_at(int sx, int sy)
{
    const char* row;
    if (sx < 0 || sy < 0 || sx >= FB_ARROW_W || sy >= FB_ARROW_H) return 0;
    row = fb_arrow98[sy];
    for (int i = 0; i < sx; i++)
        if (!row[i]) return 0;
    return row[sx] == '1' ? 1 : row[sx] == '2' ? 2 : 0;
}

void fb_set_white_arrow(int on)
{
    fb_cursor_restore();
    fb_white_arrow = on != 0;
    fb_cursor_enabled = 0;
}

static void fb_cursor_restore(void)
{
    if (!fb_cursor_valid || !fb_hw_addr)
        return;

    for (int y = 0; y < fb_cursor_save_h; ++y) {
        uint32_t *dst = (uint32_t*)((uint8_t*)fb_hw_addr +
            (uint64_t)(fb_cursor_save_y + y) * fb_hw_pitch) + fb_cursor_save_x;
        for (int x = 0; x < fb_cursor_save_w; ++x)
            dst[x] = fb_cursor_save[y * fb_cursor_save_w + x];
    }
    fb_cursor_valid = 0;
}

static void fb_cursor_draw_overlay(void)
{
    int x0, y0, x1, y1, width, height;
    int clip_x0, clip_y0, clip_x1, clip_y1;

    if (!fb_cursor_enabled || !fb_hw_addr || !fb_width || !fb_height ||
        !fb_hw_width || !fb_hw_height)
        return;

    if (fb_white_arrow)
    {
        x0 = fb_floor_mul_div(fb_cursor_x, fb_hw_width, fb_width);
        y0 = fb_floor_mul_div(fb_cursor_y, fb_hw_height, fb_height);
        x1 = x0 + FB_ARROW_W;
        y1 = y0 + FB_ARROW_H;
    }
    else
    {
        int left = fb_cursor_x - FB_CURSOR_HOT_X * FB_CURSOR_SCALE;
        int top  = fb_cursor_y - FB_CURSOR_HOT_Y * FB_CURSOR_SCALE;
        x0 = fb_floor_mul_div(left, fb_hw_width, fb_width);
        y0 = fb_floor_mul_div(top, fb_hw_height, fb_height);
        x1 = fb_ceil_mul_div(left + FB_CURSOR_SRC_WIDTH * FB_CURSOR_SCALE, fb_hw_width, fb_width);
        y1 = fb_ceil_mul_div(top + FB_CURSOR_SRC_HEIGHT * FB_CURSOR_SCALE, fb_hw_height, fb_height);
    }

    width = x1 - x0;
    height = y1 - y0;
    if (width <= 0 || height <= 0)
        return;
    if (width > FB_CURSOR_SAVE_LIMIT) width = FB_CURSOR_SAVE_LIMIT;
    if (height > FB_CURSOR_SAVE_LIMIT) height = FB_CURSOR_SAVE_LIMIT;

    clip_x0 = x0 < 0 ? 0 : x0;
    clip_y0 = y0 < 0 ? 0 : y0;
    clip_x1 = x0 + width;
    clip_y1 = y0 + height;
    if (clip_x1 > (int)fb_hw_width) clip_x1 = (int)fb_hw_width;
    if (clip_y1 > (int)fb_hw_height) clip_y1 = (int)fb_hw_height;
    if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0)
        return;

    fb_cursor_save_x = clip_x0;
    fb_cursor_save_y = clip_y0;
    fb_cursor_save_w = clip_x1 - clip_x0;
    fb_cursor_save_h = clip_y1 - clip_y0;

    for (int py = clip_y0; py < clip_y1; ++py) {
        uint32_t *row = (uint32_t*)((uint8_t*)fb_hw_addr + (uint64_t)py * fb_hw_pitch);
        int save_y = py - clip_y0;
        int sy = (int)(((int64_t)(py - y0) * FB_CURSOR_SRC_HEIGHT) / height);
        if (sy < 0) sy = 0;
        if (sy >= FB_CURSOR_SRC_HEIGHT) sy = FB_CURSOR_SRC_HEIGHT - 1;

        for (int px = clip_x0; px < clip_x1; ++px) {
            int save_x = px - clip_x0;
            int sx = (int)(((int64_t)(px - x0) * FB_CURSOR_SRC_WIDTH) / width);
            if (sx < 0) sx = 0;
            if (sx >= FB_CURSOR_SRC_WIDTH) sx = FB_CURSOR_SRC_WIDTH - 1;

            fb_cursor_save[save_y * fb_cursor_save_w + save_x] = row[px];
            if (fb_white_arrow)
            {
                int dot = fb_arrow_at(px - x0, py - y0);
                if (dot) row[px] = fb_pack_rgb(dot == 1 ? 0x000000 : 0xFFFFFF);
            }
            else if (cursor_shape[sy][sx]) row[px] ^= 0x00FFFFFFu;
        }
    }
    fb_cursor_valid = 1;
}

static void fb_sw_cursor_restore(void)
{
    if (!fb_sw_cursor_valid || !fb_back_active)
        return;

    for (int py = fb_sw_cursor_y0; py < fb_sw_cursor_y1; ++py) {
        uint32_t* row = fb_backbuffer_pixels + (uint64_t)py * fb_width;
        for (int px = fb_sw_cursor_x0; px < fb_sw_cursor_x1; ++px) {
            row[px] = fb_sw_cursor_save[(py - fb_sw_cursor_y0) *
                                        (fb_sw_cursor_x1 - fb_sw_cursor_x0) +
                                        (px - fb_sw_cursor_x0)];
        }
    }
    fb_sw_cursor_valid = 0;
}

/* Draw an arrow cursor into the logical backbuffer. The pixels underneath are
   saved and restored on the next move or draw, so there are no trails. */
void fb_cursor_draw_back(int x, int y)
{
    if (fb_virtual || !fb_back_active || !fb_width || !fb_height)
        return;

    fb_sw_cursor_restore();

    int left = x - FB_CURSOR_HOT_X * FB_SW_CURSOR_SCALE;
    int top = y - FB_CURSOR_HOT_Y * FB_SW_CURSOR_SCALE;
    int x0 = left < 0 ? 0 : left;
    int y0 = top < 0 ? 0 : top;
    int x1 = left + FB_SW_CURSOR_W;
    int y1 = top + FB_SW_CURSOR_H;
    if (x1 > (int)fb_width) x1 = (int)fb_width;
    if (y1 > (int)fb_height) y1 = (int)fb_height;
    if (x1 <= x0 || y1 <= y0) return;

    int w = x1 - x0;
    for (int py = y0; py < y1; ++py) {
        uint32_t* row = fb_backbuffer_pixels + (uint64_t)py * fb_width;
        int sy = (py - top) / FB_SW_CURSOR_SCALE;
        if (sy < 0) sy = 0;
        if (sy >= FB_CURSOR_SRC_HEIGHT) sy = FB_CURSOR_SRC_HEIGHT - 1;
        for (int px = x0; px < x1; ++px) {
            int sx = (px - left) / FB_SW_CURSOR_SCALE;
            if (sx < 0) sx = 0;
            if (sx >= FB_CURSOR_SRC_WIDTH) sx = FB_CURSOR_SRC_WIDTH - 1;
            uint32_t* dst = row + px;
            fb_sw_cursor_save[(py - y0) * w + (px - x0)] = *dst;
            if (cursor_shape[sy][sx]) *dst ^= 0x00FFFFFFu;
        }
    }

    fb_sw_cursor_x0 = x0;
    fb_sw_cursor_y0 = y0;
    fb_sw_cursor_x1 = x1;
    fb_sw_cursor_y1 = y1;
    fb_sw_cursor_valid = 1;
}

void fb_present(void) {
    if (fb_virtual) { desk_task_present(); return; }
    if (!fb_back_active || !fb_physical || !fb_hw_addr ||
        !fb_hw_width || !fb_hw_height || !fb_width || !fb_height)
        return;

    unsigned long long start = timer_us();

    fb_cursor_valid = 0;

    if (fb_width == fb_hw_width && fb_height == fb_hw_height)
    {
        uint32_t words = fb_hw_width;

        for (uint32_t y = 0; y < fb_hw_height; ++y)
        {
            uint64_t* dst = (uint64_t*)((uint8_t*)fb_hw_addr +
                (uint64_t)y * fb_hw_pitch);
            uint64_t* src = (uint64_t*)((uint8_t*)fb_backbuffer_pixels +
                (uint64_t)y * fb_pitch);
            uint32_t x = 0;

            for (; x + 1 < words; x += 2)
                *dst++ = *src++;

            if (x < words)
                *(uint32_t*)dst = *(uint32_t*)src;
        }

        fb_cursor_draw_overlay();
        fb_present_us += timer_us() - start;
        return;
    }

    for (uint32_t y = 0; y < fb_hw_height; ++y) {
        uint32_t src_y = (uint32_t)(((uint64_t)y * fb_height) / fb_hw_height);
        uint32_t *dst = (uint32_t*)((uint8_t*)fb_hw_addr + (uint64_t)y * fb_hw_pitch);
        uint32_t *src = (uint32_t*)((uint8_t*)fb_backbuffer_pixels + (uint64_t)src_y * fb_pitch);
        uint32_t src_x = 0;
        uint64_t x_rem = 0;
        for (uint32_t x = 0; x < fb_hw_width; ++x) {
            dst[x] = src[src_x];
            x_rem += fb_width;
            while (x_rem >= fb_hw_width) {
                x_rem -= fb_hw_width;
                ++src_x;
                if (src_x >= fb_width) src_x = fb_width - 1;
            }
        }
    }

    fb_cursor_draw_overlay();
    fb_present_us += timer_us() - start;
}

void fb_hide_cursor(void) {
    if (fb_virtual) return;
    fb_cursor_restore();
    fb_cursor_enabled = 0;
}

/* "mouse -cursor = false" (user) and MouseCursor(0) (a HolyC program). */
void fb_set_mouse_visible(int visible) {
    if (fb_virtual) return;
    fb_mouse_user = visible != 0;
    if (!fb_mouse_user) fb_hide_cursor();
}

void fb_set_program_mouse(int visible) {
    if (fb_virtual) return;
    fb_mouse_program = visible != 0;
    if (!fb_mouse_program) fb_hide_cursor();
}

int fb_mouse_visible(void) { return fb_mouse_user; }

void fb_draw_cursor(int x, int y) {
    if (fb_virtual) return;
    if (!fb_hw_addr || !fb_width || !fb_height ||
        !fb_mouse_user || !fb_mouse_program)
        return;

    if (fb_cursor_enabled && fb_cursor_x == x && fb_cursor_y == y && fb_cursor_valid)
        return;

    fb_cursor_restore();
    fb_cursor_x = x;
    fb_cursor_y = y;
    fb_cursor_enabled = 1;
    fb_cursor_draw_overlay();
}

void fb_draw_int(int x, int y, int value, uint32_t color) {
    char buffer[16];
    int length = 0;
    unsigned int magnitude;

    if (value < 0) {
        magnitude = (unsigned int)(-(value + 1)) + 1u;
        buffer[length++] = '-';
    } else {
        magnitude = (unsigned int)value;
    }

    char digits[12];
    int digit_count = 0;

    if (magnitude == 0) {
        digits[digit_count++] = '0';
    } else {
        while (magnitude > 0) {
            digits[digit_count++] = (char)('0' + (magnitude % 10));
            magnitude /= 10;
        }
    }

    while (digit_count > 0)
        buffer[length++] = digits[--digit_count];

    buffer[length] = '\0';

    fb_draw_text(x, y, buffer, color);
}

void fb_draw_rect(int x, int y, int w, int h, uint32_t color) {
    fb_cursor_guard(x, y, x + w, y + h);
    if (!fb_addr) return;
    color = fb_pack_rgb(color);
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            int px = x + i;
            int py = y + j;
            if (px >= (int)fb_width || py >= (int)fb_height || px < 0 || py < 0) continue;
            uint32_t* pixel = (uint32_t*)((uint8_t*)fb_addr + py * fb_pitch + px * 4);
            *pixel = color;
        }
    }
}

static void fb_put_pixel(int x, int y, uint32_t color) {
    fb_cursor_guard(x, y, x + 1, y + 1);
    if (!fb_addr) return;
    if (x < 0 || y < 0 || x >= (int)fb_width || y >= (int)fb_height) return;
    uint32_t* pixel = (uint32_t*)((uint8_t*)fb_addr + y * fb_pitch + x * 4);
    *pixel = fb_pack_rgb(color);
}

static int fb_abs(int v) {
    return v < 0 ? -v : v;
}

void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = fb_abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -fb_abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (1) {
        fb_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void fb_draw_frame(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;

    int x2 = x + w - 1;
    int y2 = y + h - 1;

    fb_draw_line(x, y, x2, y, color);
    fb_draw_line(x, y2, x2, y2, color);
    fb_draw_line(x, y, x, y2, color);
    fb_draw_line(x2, y, x2, y2, color);
}

void fb_draw_cube(int x, int y, int size, uint32_t color) {
    if (size <= 0) return;

    int d = size / 4;

    int ax = x,           ay = y;
    int bx = x + size,    by = y;
    int cx = x + size,    cy = y + size;
    int dx = x,           dy = y + size;

    int ex = x + d,       ey = y - d;
    int fx = x + size + d, fy = y - d;
    int gx = x + size + d, gy = y + size - d;
    int hx = x + d,       hy = y + size - d;

    fb_draw_line(ax, ay, bx, by, color);
    fb_draw_line(bx, by, cx, cy, color);
    fb_draw_line(cx, cy, dx, dy, color);
    fb_draw_line(dx, dy, ax, ay, color);

    fb_draw_line(ex, ey, fx, fy, color);
    fb_draw_line(fx, fy, gx, gy, color);
    fb_draw_line(gx, gy, hx, hy, color);
    fb_draw_line(hx, hy, ex, ey, color);

    fb_draw_line(ax, ay, ex, ey, color);
    fb_draw_line(bx, by, fx, fy, color);
    fb_draw_line(cx, cy, gx, gy, color);
    fb_draw_line(dx, dy, hx, hy, color);
}

void fb_draw_cube_default(uint32_t color) {
    int size = (int)(fb_width / 4);
    if (fb_height / 4 < size) size = (int)(fb_height / 4);
    if (size < 32) size = 32;

    int x = (int)(fb_width / 2) - size / 2;
    int y = (int)(fb_height / 2) - size / 2 + size / 8;

    fb_draw_cube(x, y, size, color);
}
/* ------------------------------------------------------------------ */
/* 3D / geometry primitives                                             */
/* ------------------------------------------------------------------ */

/* Fixed-point sine table: 256 entries, value = sin(i*2pi/256)*256. */
/* round(256 * sin(d)) for d = 0..90 degrees */
static const short fb_sin_quarter[91] = {
       0,   4,   9,  13,  18,  22,  27,  31,  36,  40,
      44,  49,  53,  58,  62,  66,  71,  75,  79,  83,
      88,  92,  96, 100, 104, 108, 112, 116, 120, 124,
     128, 132, 136, 139, 143, 147, 150, 154, 158, 161,
     165, 168, 171, 175, 178, 181, 184, 187, 190, 193,
     196, 199, 202, 204, 207, 210, 212, 215, 217, 219,
     222, 224, 226, 228, 230, 232, 234, 236, 237, 239,
     241, 242, 243, 245, 246, 247, 248, 249, 250, 251,
     252, 253, 254, 254, 255, 255, 255, 256, 256, 256,
     256
};

static int fb_sin(int deg)
{
    int i = deg % 360;
    if (i < 0) i += 360;
    if (i <= 90)  return  fb_sin_quarter[i];
    if (i <= 180) return  fb_sin_quarter[180 - i];
    if (i <= 270) return -fb_sin_quarter[i - 180];
    return -fb_sin_quarter[360 - i];
}

static int fb_cos(int deg)
{
    return fb_sin(deg + 90);
}

/* Public fixed-point trigonometry for NwC (result = sin/cos * 256). */
int fb_sin_deg(int deg) { return fb_sin(deg); }
int fb_cos_deg(int deg) { return fb_cos(deg); }

/* Scanline triangle fill (flat color). */
void fb_draw_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color)
{
    int miny = y0, maxy = y0;
    int i;

    if (y1 < miny) miny = y1;
    if (y2 < miny) miny = y2;
    if (y1 > maxy) maxy = y1;
    if (y2 > maxy) maxy = y2;

    if (miny < 0) miny = 0;
    if (maxy >= (int)fb_height) maxy = (int)fb_height - 1;

    for (int y = miny; y <= maxy; y++)
    {
        int xs[2];
        int n = 0;
        int ax[2] = {x0, x1}, ay[2] = {y0, y1};
        int bx[2] = {x1, x2}, by[2] = {y1, y2};
        int cx[2] = {x2, x0}, cy[2] = {y2, y0};

        for (i = 0; i < 3 && n < 2; i++)
        {
            int xa = i == 0 ? x0 : (i == 1 ? x1 : x2);
            int ya = i == 0 ? y0 : (i == 1 ? y1 : y2);
            int xb = i == 0 ? x1 : (i == 1 ? x2 : x0);
            int yb = i == 0 ? y1 : (i == 1 ? y2 : y0);

            if ((ya <= y && yb > y) || (yb <= y && ya > y))
            {
                xs[n++] = xa + (xb - xa) * (y - ya) / (yb - ya);
            }
            else if (ya == yb && ya == y)
            {
                if (n < 2) xs[n++] = xa;
                if (n < 2) xs[n++] = xb;
            }
        }
        (void)ax; (void)ay; (void)bx; (void)by; (void)cx; (void)cy;

        if (n >= 2)
        {
            int xa = xs[0], xb = xs[1];
            if (xa > xb) { int t = xa; xa = xb; xb = t; }
            if (xb < 0 || xa >= (int)fb_width) continue;
            if (xa < 0) xa = 0;
            if (xb >= (int)fb_width) xb = (int)fb_width - 1;
            for (int x = xa; x <= xb; x++) fb_put_pixel(x, y, color);
        }
    }
}

/* Project a 3D point onto the 2D screen with a simple camera.
 * x,y,z are model coordinates; cx,cy is screen center; scale is
 * the focal length in fixed-point units (perspective = scale/(scale+z)). */
static void fb_project(int x, int y, int z, int cx, int cy, int scale,
                       int* ox, int* oy)
{
    int denom = scale + z;
    if (denom < 1) denom = 1;
    *ox = cx + x * scale / denom;
    *oy = cy + y * scale / denom;
}

/* Rotate a point around X then Y (angles in degrees). */
static void fb_rotate(int x, int y, int z, int ax, int ay,
                      int* ox, int* oy, int* oz)
{
    int sx = fb_sin(ax), cx = fb_cos(ax);
    int sy = fb_sin(ay), cy = fb_cos(ay);

    /* X axis */
    int y1 = (y * cx - z * sx) / 256;
    int z1 = (y * sx + z * cx) / 256;
    /* Y axis */
    int x2 = (x * cy + z1 * sy) / 256;
    int z2 = (-x * sy + z1 * cy) / 256;

    *ox = x2;
    *oy = y1;
    *oz = z2;
}

/* Draw a 3D line with perspective projection.
 * Args: x0,y0,z0, x1,y1,z1, cx,cy, scale, color (10 args). */
void fb_draw_line3d(int x0, int y0, int z0, int x1, int y1, int z1,
                    int cx, int cy, int scale, uint32_t color)
{
    int ax, ay, bx, by;
    fb_project(x0, y0, z0, cx, cy, scale, &ax, &ay);
    fb_project(x1, y1, z1, cx, cy, scale, &bx, &by);
    fb_draw_line(ax, ay, bx, by, color);
}

/* Rotating wireframe cube.
 * Args: cx,cy,size,rx,ry,depth,color (7 args). */
void fb_draw_cube3d(int cx, int cy, int size, int rx, int ry,
                    int depth, uint32_t color)
{
    int h = size / 2;
    int v[8][3] = {
        {-h,-h,-h}, {h,-h,-h}, {h,h,-h}, {-h,h,-h},
        {-h,-h, h}, {h,-h, h}, {h,h, h}, {-h,h, h}
    };
    static const int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0}, {4,5},{5,6},{6,7},{7,4}, {0,4},{1,5},{2,6},{3,7}
    };
    int px[8], py[8];

    for (int i = 0; i < 8; i++)
    {
        int ox, oy, oz;
        fb_rotate(v[i][0], v[i][1], v[i][2], rx, ry, &ox, &oy, &oz);
        if (depth) oz += depth;
        fb_project(ox, oy, oz, cx, cy, size * 2, &px[i], &py[i]);
    }
    for (int i = 0; i < 12; i++)
        fb_draw_line(px[edges[i][0]], py[edges[i][0]],
                     px[edges[i][1]], py[edges[i][1]], color);
}

/* Rotating wireframe pyramid (square base + apex).
 * Args: cx,cy,size,rx,ry,depth,color (7 args). */
void fb_draw_pyramid3d(int cx, int cy, int size, int rx, int ry,
                       int depth, uint32_t color)
{
    int h = size / 2;
    int v[5][3] = {
        {-h, h,-h}, {h, h,-h}, {h, h, h}, {-h, h, h},
        { 0,-h, 0}
    };
    static const int edges[8][2] = {
        {0,1},{1,2},{2,3},{3,0}, {0,4},{1,4},{2,4},{3,4}
    };
    int px[5], py[5];

    for (int i = 0; i < 5; i++)
    {
        int ox, oy, oz;
        fb_rotate(v[i][0], v[i][1], v[i][2], rx, ry, &ox, &oy, &oz);
        if (depth) oz += depth;
        fb_project(ox, oy, oz, cx, cy, size * 2, &px[i], &py[i]);
    }
    for (int i = 0; i < 8; i++)
        fb_draw_line(px[edges[i][0]], py[edges[i][0]],
                     px[edges[i][1]], py[edges[i][1]], color);
}

void fb_draw_text(int x, int y, const char* text, uint32_t color) {
    fb_cursor_lift();
    if (text == 0) return;

    color = fb_pack_rgb(color);

    int cx = x;
    const char* cursor = text;
    uint32_t cp = 0;

    while (utf8_next(&cursor, &cp)) {
        if (cp == '\n') {
            cx = x;
            y += 8;
            continue;
        }

        const uint8_t* glyph = fb_glyph_for_cp(cp);

        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if (!((glyph[row] >> col) & 1)) continue;

                int px = cx + col;
                int py = y + row;
                if (px < 0 || py < 0 || px >= (int)fb_width || py >= (int)fb_height)
                    continue;

                uint32_t* pixel = (uint32_t*)((uint8_t*)fb_addr + py * fb_pitch + px * 4);
                *pixel = color;
            }
        }

        cx += 8;
    }
}

void fb_draw_window(int x, int y, int w, int h, uint32_t color, const char* title) {
    if (w < 24 || h < 24) return;

    const uint32_t face = 0x00C0C0C0;
    const uint32_t light = 0x00FFFFFF;
    const uint32_t dark = 0x00404040;
    const uint32_t shadow = 0x00808080;

    fb_draw_rect(x, y, w, h, face);

    fb_draw_line(x, y, x + w - 1, y, light);
    fb_draw_line(x, y, x, y + h - 1, light);
    fb_draw_line(x, y + h - 1, x + w - 1, y + h - 1, dark);
    fb_draw_line(x + w - 1, y, x + w - 1, y + h - 1, dark);

    fb_draw_line(x + 2, y + 2, x + w - 3, y + 2, shadow);
    fb_draw_line(x + 2, y + 2, x + 2, y + h - 3, shadow);

    int title_y = y + 3;
    int title_h = 20;
    int title_x = x + 3;
    int title_w = w - 6;

    if (title_w > 0) {
        fb_draw_rect(title_x, title_y, title_w, title_h, color);

        fb_draw_line(title_x, title_y, title_x + title_w - 1, title_y, light);
        fb_draw_line(title_x, title_y, title_x, title_y + title_h - 1, light);
        fb_draw_line(title_x, title_y + title_h - 1,
                     title_x + title_w - 1, title_y + title_h - 1, dark);

        if (title != 0 && title[0] != '\0')
            fb_draw_text(title_x + 5, title_y + 6, title, 0x00FFFFFF);

        int bx = x + w - 20;
        int by = y + 7;

        fb_draw_rect(bx, by, 14, 14, face);
        fb_draw_line(bx, by, bx + 13, by, light);
        fb_draw_line(bx, by, bx, by + 13, light);
        fb_draw_line(bx, by + 13, bx + 13, by + 13, dark);
        fb_draw_line(bx + 13, by, bx + 13, by + 13, dark);

        fb_draw_line(bx + 4, by + 4, bx + 9, by + 9, 0x00000000);
        fb_draw_line(bx + 9, by + 4, bx + 4, by + 9, 0x00000000);
    }
}

static uint32_t aero_isqrt(uint32_t n)
{
    uint32_t res = 0;
    uint32_t bit = 1u << 30;

    while (bit > n)
        bit >>= 2;

    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }

    return res;
}

static int aero_fast_format(void)
{
    return fb_red_size == 8 && fb_green_size == 8 && fb_blue_size == 8;
}

static uint32_t aero_unpack(uint32_t pixel)
{
    uint32_t r = (pixel >> fb_red_pos)   & ((1u << fb_red_size)   - 1u);
    uint32_t g = (pixel >> fb_green_pos) & ((1u << fb_green_size) - 1u);
    uint32_t b = (pixel >> fb_blue_pos)  & ((1u << fb_blue_size)  - 1u);

    if (fb_red_size != 8)   r = (r * 255u) / ((1u << fb_red_size)   - 1u);
    if (fb_green_size != 8) g = (g * 255u) / ((1u << fb_green_size) - 1u);
    if (fb_blue_size != 8)  b = (b * 255u) / ((1u << fb_blue_size)  - 1u);

    return (r << 16) | (g << 8) | b;
}

static uint32_t aero_lerp(uint32_t a, uint32_t b, int num, int den)
{
    uint32_t out = 0;
    int shift;

    if (den <= 0)
        return a;
    if (num < 0) num = 0;
    if (num > den) num = den;

    for (shift = 16; shift >= 0; shift -= 8) {
        int ca = (int)((a >> shift) & 0xFFu);
        int cb = (int)((b >> shift) & 0xFFu);
        int c  = ca + ((cb - ca) * num) / den;
        if (c < 0) c = 0;
        if (c > 255) c = 255;
        out |= ((uint32_t)c) << shift;
    }

    return out;
}

static uint32_t aero_mix(uint32_t dst, uint32_t src, int al)
{
    int ia = 256 - al;
    uint32_t r = ((((dst >> 16) & 0xFFu) * ia) + (((src >> 16) & 0xFFu) * al)) >> 8;
    uint32_t g = ((((dst >> 8)  & 0xFFu) * ia) + (((src >> 8)  & 0xFFu) * al)) >> 8;
    uint32_t b = (((dst & 0xFFu) * ia) + ((src & 0xFFu) * al)) >> 8;
    return (r << 16) | (g << 8) | b;
}

static void aero_blend(int x, int y, uint32_t rgb, int alpha)
{
    fb_cursor_lift();
    uint32_t* p;

    if (alpha <= 0)
        return;
    if (x < 0 || y < 0 || x >= (int)fb_width || y >= (int)fb_height)
        return;

    p = (uint32_t*)((uint8_t*)fb_addr + (uint32_t)y * fb_pitch + (uint32_t)x * 4);

    if (alpha >= 255) {
        *p = fb_pack_rgb(rgb);
        return;
    }

    *p = fb_pack_rgb(aero_mix(aero_unpack(*p), rgb, alpha + (alpha >> 7)));
}

static void aero_span(int py, int xl256, int xr256, uint32_t rgb, int alpha)
{
    fb_cursor_lift();
    int xl, xr, i;
    uint32_t* row;

    if (py < 0 || py >= (int)fb_height || xr256 <= xl256 || alpha <= 0)
        return;

    xl = xl256 >> 8;
    xr = (xr256 - 1) >> 8;

    if (xl == xr) {
        aero_blend(xl, py, rgb, (alpha * (xr256 - xl256)) >> 8);
        return;
    }

    aero_blend(xl, py, rgb, (alpha * (256 - (xl256 & 255))) >> 8);
    aero_blend(xr, py, rgb, (alpha * (((xr256 - 1) & 255) + 1)) >> 8);

    xl += 1;
    xr -= 1;
    if (xl < 0) xl = 0;
    if (xr >= (int)fb_width) xr = (int)fb_width - 1;
    if (xl > xr)
        return;

    row = (uint32_t*)((uint8_t*)fb_addr + (uint32_t)py * fb_pitch);

    if (alpha >= 255) {
        uint32_t packed = fb_pack_rgb(rgb);
        for (i = xl; i <= xr; i++)
            row[i] = packed;
    } else if (aero_fast_format()) {
        int a = alpha + (alpha >> 7);
        int ia = 256 - a;
        uint32_t sr = ((rgb >> 16) & 0xFFu) * (uint32_t)a;
        uint32_t sg = ((rgb >> 8)  & 0xFFu) * (uint32_t)a;
        uint32_t sb = (rgb & 0xFFu) * (uint32_t)a;
        uint32_t rp = fb_red_pos, gp = fb_green_pos, bp = fb_blue_pos;

        for (i = xl; i <= xr; i++) {
            uint32_t p = row[i];
            uint32_t r = ((((p >> rp) & 0xFFu) * (uint32_t)ia) + sr) >> 8;
            uint32_t g = ((((p >> gp) & 0xFFu) * (uint32_t)ia) + sg) >> 8;
            uint32_t b = ((((p >> bp) & 0xFFu) * (uint32_t)ia) + sb) >> 8;
            row[i] = (r << rp) | (g << gp) | (b << bp);
        }
    } else {
        for (i = xl; i <= xr; i++)
            aero_blend(i, py, rgb, alpha);
    }
}

static int aero_corner_inset(int r, int j, int h)
{
    int k;
    int yc;
    uint32_t v;

    if (r <= 0)
        return 0;

    if (j < r)
        k = j;
    else if (j >= h - r)
        k = h - 1 - j;
    else
        return 0;

    yc = 2 * (r - k) - 1;
    v = (uint32_t)(4 * r * r - yc * yc);
    return r * 256 - (int)aero_isqrt(v * 16384u);
}

static void aero_rbox(int x, int y, int w, int h, int r,
                      uint32_t c1, uint32_t c2, int alpha)
{
    int j;

    if (!fb_addr || w <= 0 || h <= 0)
        return;

    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r > 40) r = 40;
    if (r < 0) r = 0;

    for (j = 0; j < h; j++) {
        uint32_t rgb;
        int inset;

        if (y + j < 0 || y + j >= (int)fb_height)
            continue;

        rgb = (c1 == c2) ? c1 : aero_lerp(c1, c2, j, h > 1 ? h - 1 : 1);
        inset = aero_corner_inset(r, j, h);
        aero_span(y + j, x * 256 + inset, (x + w) * 256 - inset, rgb, alpha);
    }
}

void fb_draw_gradient(int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
    aero_rbox(x, y, w, h, 0, top, bottom, 255);
}

void fb_draw_rgrad(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom)
{
    aero_rbox(x, y, w, h, r, top, bottom, 255);
}

void fb_draw_glass(int x, int y, int w, int h, int r, uint32_t color, int alpha)
{
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    aero_rbox(x, y, w, h, r, color, color, alpha);
}

void fb_draw_ellipse(int x, int y, int w, int h, uint32_t c1, uint32_t c2, int alpha)
{
    int j;

    if (!fb_addr || w <= 0 || h <= 0)
        return;
    if (w > 4000 || h > 4000)
        return;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;

    for (j = 0; j < h; j++) {
        int dy = 2 * j + 1 - h;
        uint32_t v = (uint32_t)(h * h - dy * dy);
        uint32_t s = aero_isqrt(v << 8) * 16u;        /* sqrt(v) * 256, no overflow for h <= 4000 */
        uint32_t half = (uint32_t)(((unsigned long long)w * s) / (unsigned long long)(2 * h)); /* 1/256 px */
        int cx256 = x * 256 + (w * 256) / 2;
        uint32_t rgb;

        if (y + j < 0 || y + j >= (int)fb_height)
            continue;

        rgb = (c1 == c2) ? c1 : aero_lerp(c1, c2, j, h > 1 ? h - 1 : 1);
        aero_span(y + j, cx256 - (int)half, cx256 + (int)half, rgb, alpha);
    }
}

void fb_draw_orb(int cx, int cy, int r, uint32_t color)
{
    int dx, dy;
    int r2;
    uint32_t light, dark, white;

    if (!fb_addr || r <= 0)
        return;

    r2    = r * r;
    white = 0xFFFFFF;
    light = aero_lerp(color, white, 150, 255);
    dark  = aero_lerp(color, 0x000000, 90, 255);

    for (dy = -r; dy <= r; dy++) {
        for (dx = -r; dx <= r; dx++) {
            int d2 = dx * dx + dy * dy;
            int hx, hy, hd2, lim2;
            int a = 255;
            uint32_t rgb;

            if (d2 > r2 + r)
                continue;

            if (d2 > r2 - r) {
                a = ((r2 + r - d2) * 255) / (2 * r);
                if (a < 0) a = 0;
                if (a > 255) a = 255;
            }

            hx = dx + r / 3;
            hy = dy + r / 3;
            hd2 = hx * hx + hy * hy;
            lim2 = (r * r * 9) / 4;
            if (hd2 > lim2) hd2 = lim2;

            if (hd2 < lim2 / 2)
                rgb = aero_lerp(light, color, hd2, lim2 / 2);
            else
                rgb = aero_lerp(color, dark, hd2 - lim2 / 2, lim2 / 2);

            if (dy > r / 2) {
                int t = dy - r / 2;
                rgb = aero_lerp(rgb, light, t * t, (r / 2 + 1) * (r / 2 + 1) * 2);
            }

            aero_blend(cx + dx, cy + dy, rgb, a);
        }
    }

    {
        int gw = r * 3 / 2;
        int gh = r * 2 / 3;
        int gx = cx - gw / 2;
        int gy = cy - r + r / 6;
        int yy, xx;

        if (gw < 2 || gh < 2)
            return;

        for (yy = 0; yy < gh; yy++) {
            for (xx = 0; xx < gw; xx++) {
                int ex = xx * 2 - gw;
                int ey = yy * 2 - gh;
                int e2 = (ex * ex * 4096) / (gw * gw) + (ey * ey * 4096) / (gh * gh);
                int ga;

                if (e2 > 4096)
                    continue;

                ga = 150 - (yy * 150) / gh;
                aero_blend(gx + xx, gy + yy, white, ga * (4096 - e2) / 4096 + 20);
            }
        }
    }
}

void fb_draw_bubble(int cx, int cy, int r, int alpha)
{
    int dx, dy, r2;

    if (!fb_addr || r < 3)
        return;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;

    r2 = r * r;

    for (dy = -r; dy <= r; dy++) {
        for (dx = -r; dx <= r; dx++) {
            int d2 = dx * dx + dy * dy;
            int t, a, edge;
            uint32_t rgb = 0xFFFFFF;

            if (d2 > r2 + r)
                continue;

            t = (d2 * 256) / r2;
            if (t > 256) t = 256;

            a = 10 + (t * t * 60) / 65536;

            if (dx + dy > r / 2 && d2 > r2 / 3)
                { rgb = 0xC8F4FF; a += 28; }

            edge = r2 - d2;
            if (edge < r) {
                a += 90;
                if (edge < 0)
                    a = (a * (r + edge)) / r;
            }

            a = (a * alpha) / 255;
            aero_blend(cx + dx, cy + dy, rgb, a);
        }
    }

    {
        int hr = r / 4;
        int hx = cx - r / 2;
        int hy = cy - r / 2;
        int yy, xx;

        if (hr < 1) hr = 1;
        for (yy = -hr; yy <= hr; yy++)
            for (xx = -hr; xx <= hr; xx++) {
                int e = xx * xx + yy * yy;
                if (e <= hr * hr)
                    aero_blend(hx + xx, hy + yy, 0xFFFFFF,
                               (((hr * hr - e) * 200) / (hr * hr + 1) + 40) * alpha / 255);
            }
    }
}

/* Stretch a 0x00RRGGBB image over the whole screen (used by the 3D renderer). */
void fb_blit_scaled(const uint32_t* src, int w, int h)
{
    fb_cursor_lift();
    static uint32_t row[FB_BACKBUFFER_WIDTH];
    int last = -1;

    if (!fb_addr || fb_bpp != 32 || w <= 0 || h <= 0 ||
        fb_width > FB_BACKBUFFER_WIDTH)
        return;

    for (uint32_t y = 0; y < fb_height; y++)
    {
        int sy = (int)((uint64_t)y * (uint32_t)h / fb_height);
        uint32_t* dst = (uint32_t*)((uint8_t*)fb_addr + (uint64_t)y * fb_pitch);

        if (sy != last)
        {
            const uint32_t* line = src + (uint64_t)sy * (uint32_t)w;
            for (uint32_t x = 0; x < fb_width; x++)
                row[x] = fb_pack_rgb(line[(uint64_t)x * (uint32_t)w / fb_width]);
            last = sy;
        }
        for (uint32_t x = 0; x < fb_width; x++)
            dst[x] = row[x];
    }
    if (fb_virtual) desk_task_present();    /* a whole frame was drawn */
}

/* ---------- NwDesk surfaces -------------------------------------------- */

static struct {
    uint32_t* addr;
    uint32_t pitch, width, height;
    int back;
} fb_main_state;

void fb_virtual_target(uint32_t* pixels, uint32_t w, uint32_t h)
{
    fb_addr = pixels;
    fb_pitch = w * 4u;
    fb_width = w;
    fb_height = h;
}

void fb_virtual_enter(uint32_t* pixels, uint32_t w, uint32_t h)
{
    fb_main_state.addr = fb_addr;
    fb_main_state.pitch = fb_pitch;
    fb_main_state.width = fb_width;
    fb_main_state.height = fb_height;
    fb_main_state.back = fb_back_active;
    fb_virtual = 1;
    fb_back_active = 0;
    fb_virtual_target(pixels, w, h);
}

void fb_virtual_leave(void)
{
    fb_addr = fb_main_state.addr;
    fb_pitch = fb_main_state.pitch;
    fb_width = fb_main_state.width;
    fb_height = fb_main_state.height;
    fb_back_active = fb_main_state.back;
    fb_virtual = 0;
}

/* Stretch a surface (already in screen pixel format) into a rectangle of the
   current screen.  Shrinking averages the pixels so small text stays legible. */
void fb_blit_surface(const uint32_t* src, int sw, int sh,
                     int x, int y, int w, int h)
{
    static int xs[FB_BACKBUFFER_WIDTH + 1];

    if (!fb_addr || !src || w <= 0 || h <= 0 || w > FB_BACKBUFFER_WIDTH)
        return;
    fb_cursor_lift();
    for (int i = 0; i <= w; i++) xs[i] = (int)((int64_t)i * sw / w);

    for (int dy = 0; dy < h; dy++)
    {
        int py = y + dy;
        if (py < 0 || py >= (int)fb_height) continue;
        uint32_t* dst = (uint32_t*)((uint8_t*)fb_addr + (uint64_t)py * fb_pitch);
        int y0 = (int)((int64_t)dy * sh / h);
        int y1 = (int)((int64_t)(dy + 1) * sh / h);
        const uint32_t* a = src + (uint64_t)y0 * sw;
        const uint32_t* b = src + (uint64_t)(y1 > y0 + 1 ? y0 + 1 : y0) * sw;

        for (int dx = 0; dx < w; dx++)
        {
            int px = x + dx;
            if (px < 0 || px >= (int)fb_width) continue;
            int x0 = xs[dx];
            int x1 = xs[dx + 1] > x0 + 1 ? x0 + 1 : x0;
            uint32_t p = a[x0];
            if (x1 != x0 || a != b)
            {
                uint32_t top = ((p >> 1) & 0x7F7F7F7Fu) + ((a[x1] >> 1) & 0x7F7F7F7Fu);
                uint32_t low = ((b[x0] >> 1) & 0x7F7F7F7Fu) + ((b[x1] >> 1) & 0x7F7F7F7Fu);
                p = ((top >> 1) & 0x7F7F7F7Fu) + ((low >> 1) & 0x7F7F7F7Fu);
            }
            dst[px] = p;
        }
    }
}

/* Show one rectangle of the back buffer without repainting the screen. */
void fb_present_rect(int x, int y, int w, int h)
{
    if (!fb_back_active || !fb_hw_addr) return;
    if (fb_width != fb_hw_width || fb_height != fb_hw_height) { fb_present(); return; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)fb_width) w = (int)fb_width - x;
    if (y + h > (int)fb_height) h = (int)fb_height - y;
    if (w <= 0 || h <= 0) return;
    fb_cursor_restore();
    for (int row = y; row < y + h; row++)
    {
        uint32_t* dst = (uint32_t*)((uint8_t*)fb_hw_addr + (uint64_t)row * fb_hw_pitch);
        const uint32_t* src = (const uint32_t*)((uint8_t*)fb_addr + (uint64_t)row * fb_pitch);
        for (int col = x; col < x + w; col++) dst[col] = src[col];
    }
    fb_cursor_draw_overlay();
}
