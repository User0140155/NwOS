#define NWOS_INCLUDE_CHAR_SYMBOL_H
#define NWOS_INCLUDE_FONT_H
#define NWOS_INCLUDE_UTF8_H
#include "nwos_internal.h"
#include "theme.h"
#include "../input/clipboard.h"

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

/* Mouse selection, in logical lines. Each window has its own. */
static int sel_on;
static int sel_a_line, sel_a_col, sel_b_line, sel_b_col;

/* While a line is being edited, where its cursor is (-1: last line). */
int term_input_line = -1;
int term_input_col = 0;

void terminal_select_clear(void)
{
    sel_on = 0;
}

int terminal_select_active(void)
{
    return sel_on;
}

void terminal_select_set(int a_line, int a_col, int b_line, int b_col)
{
    sel_on = 1;
    sel_a_line = a_line; sel_a_col = a_col;
    sel_b_line = b_line; sel_b_col = b_col;
}

static void select_bounds(int* from, int* to)
{
    int a = sel_a_line * WIDTH + sel_a_col;
    int b = sel_b_line * WIDTH + sel_b_col;

    *from = a < b ? a : b;
    *to = a < b ? b : a;
}

unsigned char terminal_cell_color(int logical_line, int col, unsigned char color)
{
    int from, to, at;

    if (!sel_on)
        return color;
    select_bounds(&from, &to);
    at = logical_line * WIDTH + col;
    if (at < from || at > to)
        return color;
    return (unsigned char)((TERM_COLOR_LIGHT_GRAY << 4) | TERM_COLOR_BLUE);
}

void terminal_select_copy(void)
{
    int from, to, line;

    if (!sel_on)
        return;
    select_bounds(&from, &to);
    clipboard_begin();

    for (line = from / WIDTH; line <= to / WIDTH && line < line_count; line++)
    {
        const uint32_t* cells = line_buffer[(line_start + line) % SCROLLBACK_LINES];
        int first = line == from / WIDTH ? from % WIDTH : 0;
        int last = line == to / WIDTH ? to % WIDTH : WIDTH - 1;
        int full = (cells[WIDTH - 1] & 0xFFFFu) != ' ';
        int end = last, x;

        while (end >= first && (cells[end] & 0xFFFFu) == ' ')
            end--;
        for (x = first; x <= end; x++)
        {
            uint32_t c = cells[x] & 0xFFFFu;

            clipboard_add(c >= 32 && c < 127 ? (char)c : '?');
        }
        /* a line filled to the edge goes on in the next one */
        if (line < to / WIDTH && !full)
            clipboard_add('\n');
    }
}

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
    int logical = (physical_line - line_start + SCROLLBACK_LINES) % SCROLLBACK_LINES;
    term_draw_cell_mode(col, screen_row, cell & 0xFFFFu,
                        terminal_cell_color(logical, col, (unsigned char)(cell >> 16)));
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
                            terminal_cell_color(logical_line, x,
                                                (unsigned char)(cell >> 16)));
    }
}
