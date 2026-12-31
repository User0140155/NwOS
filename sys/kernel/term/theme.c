#include "nwos_internal.h"
#include "../fb.h"
#include "../image/img_decoder.h"
#include "theme.h"

int cfg_theme = THEME_DEFAULT;

static unsigned char theme_file[384u * 1024u];
static uint16_t theme_pixels[NW_IMAGE_MAX_PIXELS];
static unsigned int theme_w = 0;
static unsigned int theme_h = 0;

static int theme_image_load(void)
{
    unsigned int size = 0;

    if (theme_w && theme_h)
        return 1;

    if (!fs_read_binary_path(THEME_FURRY_IMAGE, theme_file,
                             sizeof(theme_file), &size))
        return 0;

    if (nw_image_decode(theme_file, size, theme_pixels, NW_IMAGE_MAX_PIXELS,
                        &theme_w, &theme_h) != 0)
    {
        theme_w = 0;
        theme_h = 0;
        return 0;
    }
    return 1;
}

int theme_furry_active(void)
{
    return cfg_theme == THEME_FURRY && theme_image_load();
}

void theme_logo_fit(int max_w, int max_h, int* w, int* h)
{
    *w = max_w;
    *h = max_h;
    if (!theme_w || !theme_h)
        return;

    if ((unsigned int)max_w * theme_h > (unsigned int)max_h * theme_w)
        *w = (int)((unsigned int)max_h * theme_w / theme_h);
    else
        *h = (int)((unsigned int)max_w * theme_h / theme_w);
}

static uint16_t theme_sample(int x, int y, int w, int h)
{
    unsigned int x0 = (unsigned int)x * theme_w / (unsigned int)w;
    unsigned int x1 = (unsigned int)(x + 1) * theme_w / (unsigned int)w;
    unsigned int y0 = (unsigned int)y * theme_h / (unsigned int)h;
    unsigned int y1 = (unsigned int)(y + 1) * theme_h / (unsigned int)h;
    unsigned int r = 0, g = 0, b = 0, n = 0;

    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;

    for (unsigned int sy = y0; sy < y1 && sy < theme_h; sy++)
    {
        for (unsigned int sx = x0; sx < x1 && sx < theme_w; sx++)
        {
            uint16_t p = theme_pixels[sy * theme_w + sx];
            r += (p >> 11) & 0x1Fu;
            g += (p >> 5) & 0x3Fu;
            b += p & 0x1Fu;
            n++;
        }
    }

    if (!n)
        return 0;
    return (uint16_t)(((r / n) << 11) | ((g / n) << 5) | (b / n));
}

static void theme_blit(int x, int y, int w, int h,
                       int cx0, int cy0, int cx1, int cy1)
{
    static uint16_t line[256];

    for (int py = cy0; py < cy1; py++)
    {
        int px = cx0;
        while (px < cx1)
        {
            int run = cx1 - px;
            if (run > 256) run = 256;

            for (int i = 0; i < run; i++)
            {
                int ix = px + i - x;
                int iy = py - y;
                line[i] = (ix >= 0 && ix < w && iy >= 0 && iy < h)
                        ? theme_sample(ix, iy, w, h) : 0;
            }
            fb_draw_image(px, py, line, run, 1);
            px += run;
        }
    }
}

void theme_logo_draw(int x, int y, int w, int h)
{
    if (!theme_w || !theme_h || w <= 0 || h <= 0)
        return;
    theme_blit(x, y, w, h, x, y, x + w, y + h);
}

void theme_logo_draw_cell(int x0, int y0, int x1, int y1, unsigned int code)
{
    unsigned int index = code - THEME_LOGO_FIRST;
    int col = (int)(index % THEME_LOGO_COLS);
    int row = (int)(index / THEME_LOGO_COLS);
    int screen_w = (int)fb_get_width();
    int screen_h = (int)fb_get_height();
    int area_w = THEME_LOGO_COLS * screen_w / WIDTH;
    int area_h = THEME_LOGO_ROWS * screen_h / HEIGHT;
    int w = 0, h = 0;

    if (!theme_w || !theme_h)
        return;

    theme_logo_fit(area_w, area_h, &w, &h);

    int area_x = x0 - col * screen_w / WIDTH;
    int area_y = y0 - row * screen_h / HEIGHT;

    theme_blit(area_x + (area_w - w) / 2, area_y + (area_h - h) / 2, w, h,
               x0, y0, x1, y1);
}

static int theme_word(const char* args, const char* word)
{
    while (*args == ' ') args++;
    while (*word && *args == *word) { args++; word++; }
    while (*args == ' ') args++;
    return !*word && !*args;
}

void theme_command(const char* args)
{
    if (!args)
        args = "";

    if (theme_word(args, "furry"))
    {
        if (!theme_image_load())
        {
            print_error("Switch-theme: cannot load " THEME_FURRY_IMAGE "\n");
            print("On an already installed system run 'sudo recovery' and choose Repair.\n");
            return;
        }
        cfg_theme = THEME_FURRY;
        settings_save();
        print_success("Theme: furry\n");
    }
    else if (theme_word(args, "default"))
    {
        cfg_theme = THEME_DEFAULT;
        settings_save();
        print_success("Theme: default\n");
    }
    else
    {
        print("Usage: Switch-theme furry|default   (current: ");
        print(cfg_theme == THEME_FURRY ? "furry" : "default");
        print(")\n");
    }
}
