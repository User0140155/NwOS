#define NWOS_INCLUDE_CHAR_SYMBOL_H
#define NWOS_INCLUDE_FONT_H
#define NWOS_INCLUDE_UTF8_H
#include "nwos_internal.h"
#include "theme.h"

static void term_draw_cell_transparent(int cx, int cy, uint32_t c, unsigned char color);

int fb_graphics_mode = 0;

unsigned char text_color = TERM_COLOR_LIGHT_GRAY;
unsigned char base_color = TERM_COLOR_LIGHT_GRAY;
unsigned char prompt_color = TERM_COLOR_CYAN;

static volatile uint16_t* video =
    (volatile uint16_t*)0xB8000;

uint32_t line_buffer[SCROLLBACK_LINES][WIDTH];

int line_start = 0;
int line_count = 0;

int cursor_col = 0;
int view_offset = 0;

int terminal_display_initialized = 0;
int term_rows = 60;

/* A new terminal window starts from a clean console. */
void terminal_console_defaults(int rows)
{
    term_rows = rows;
    fb_graphics_mode = 0;
}

/* A program's graphics window has its own screen; the text comes back after. */
static uint32_t saved_lines[SCROLLBACK_LINES][WIDTH];
static int saved_start, saved_count, saved_col, saved_view;

void terminal_save_screen(void)
{
    for (int i = 0; i < SCROLLBACK_LINES; i++)
        for (int x = 0; x < WIDTH; x++) saved_lines[i][x] = line_buffer[i][x];
    saved_start = line_start; saved_count = line_count;
    saved_col = cursor_col; saved_view = view_offset;
}

void terminal_restore_screen(void)
{
    for (int i = 0; i < SCROLLBACK_LINES; i++)
        for (int x = 0; x < WIDTH; x++) line_buffer[i][x] = saved_lines[i][x];
    line_start = saved_start; line_count = saved_count;
    cursor_col = saved_col; view_offset = saved_view;
    terminal_display_initialized = 1;
    render_view();
}
void terminal_new_line(void)
{
    int idx;

    if (line_count < SCROLLBACK_LINES)
    {
        idx = (line_start + line_count) % SCROLLBACK_LINES;
        line_count++;
    }
    else
    {
        idx = line_start;
        line_start = (line_start + 1) % SCROLLBACK_LINES;
    }

    for (int x = 0; x < WIDTH; x++)
    {
        line_buffer[idx][x] =
            (uint32_t)' ' | ((uint32_t)TERM_COLOR_LIGHT_GRAY << 16);
    }

    cursor_col = 0;
}
void terminal_set_cell(int col, uint32_t c)
{
    int idx = (line_start + line_count - 1) % SCROLLBACK_LINES;

    line_buffer[idx][col] =
        (c & 0xFFFFu) | ((uint32_t)text_color << 16);
}
void term_draw_cell(int cx, int cy, uint32_t c, unsigned char color)
{
    int w = (int)fb_get_width();
    int h = (int)fb_get_height();

    if (w <= 0 || h <= 0) return;

    if (c >= THEME_LOGO_FIRST && c <= THEME_LOGO_LAST)
    {
        theme_logo_draw_cell(cx * w / WIDTH, cy * h / HEIGHT,
                             (cx + 1) * w / WIDTH, (cy + 1) * h / HEIGHT, c);
        return;
    }

    fb_draw_char_box(cx * w / WIDTH, cy * h / HEIGHT,
                     (cx + 1) * w / WIDTH, (cy + 1) * h / HEIGHT,
                     c, color);
}

static void term_draw_cell_transparent(int cx, int cy, uint32_t c, unsigned char color)
{
    int w = (int)fb_get_width();
    int h = (int)fb_get_height();

    if (w <= 0 || h <= 0) return;

    if (c >= THEME_LOGO_FIRST && c <= THEME_LOGO_LAST)
    {
        theme_logo_draw_cell(cx * w / WIDTH, cy * h / HEIGHT,
                             (cx + 1) * w / WIDTH, (cy + 1) * h / HEIGHT, c);
        return;
    }

    fb_draw_char_box_transparent(cx * w / WIDTH, cy * h / HEIGHT,
                                 (cx + 1) * w / WIDTH, (cy + 1) * h / HEIGHT,
                                 c, color);
}

int terminal_cursor_row(void)
{
    if (line_count <= 1)
        return 0;

    int row = line_count - 1;
    if (row >= HEIGHT)
        row = HEIGHT - 1;
    return row;
}

int terminal_current_line_index(void)
{
    if (line_count <= 0)
        return -1;

    return (line_start + line_count - 1) % SCROLLBACK_LINES;
}

void term_draw_cell_mode(int cx, int cy, uint32_t c, unsigned char color)
{
    if (fb_graphics_mode)
        term_draw_cell_transparent(cx, cy, c, color);
    else
        term_draw_cell(cx, cy, c, color);
}

void terminal_draw_stored_cell(int physical_line, int col, int screen_row)
{
    if (!fb_is_available() || physical_line < 0 || col < 0 || col >= WIDTH)
        return;

    uint32_t cell = line_buffer[physical_line][col];
    term_draw_cell_mode(col, screen_row, cell & 0xFFFFu,
                        (unsigned char)(cell >> 16));
}

void terminal_draw_row(int logical_line, int screen_row)
{
    if (!fb_is_available() || logical_line < 0 ||
        logical_line >= line_count || screen_row < 0 || screen_row >= HEIGHT)
        return;

    int idx = (line_start + logical_line) % SCROLLBACK_LINES;
    for (int x = 0; x < WIDTH; ++x)
    {
        uint32_t cell = line_buffer[idx][x];
        term_draw_cell_mode(x, screen_row, cell & 0xFFFFu,
                            (unsigned char)(cell >> 16));
    }
}
