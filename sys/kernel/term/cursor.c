/*
 * Text cursor (TempleOS style blinking block) and the always-on mouse pointer.
 *
 * /etc/cursors/cursor.conf
 *     templeos_cursor=1    yellow/black block; 0 = the old underscore
 *     mouse_cursor=1       0 hides the mouse pointer
 */
#include "nwos_internal.h"
#include "../fb.h"

#define CURSOR_CONF "/etc/cursors/cursor.conf"

extern int mouse_x(void);
extern int mouse_y(void);
extern int gui_term_capture;
unsigned long long timer_ms(void);

static int block_cursor = 1;
static int input_depth;
static int phase;                       /* 0 yellow, 1 background */
static unsigned long long phase_ms;
static int at_col = -1, at_row = -1;
static int ready;                       /* settings have been read */

static int conf_value(const char* text, const char* key, int fallback)
{
    for (const char* line = text; *line; ) {
        const char* p = line;
        const char* k = key;
        while (*p == ' ') p++;
        while (*k && *p == *k) { p++; k++; }
        if (!*k) {
            while (*p == ' ') p++;
            if (*p == '=') {
                p++;
                while (*p == ' ') p++;
                if (*p == '0' || *p == 'f') return 0;
                if (*p == '1' || *p == 't') return 1;
            }
        }
        while (*line && *line != '\n') line++;
        if (*line) line++;
    }
    return fallback;
}

static void cursor_load_config(void)
{
    static char text[256];
    unsigned int got = 0;

    ready = 1;
    if (!fs_read_binary_path(CURSOR_CONF, (unsigned char*)text,
                             sizeof(text) - 1, &got))
        return;
    text[got] = '\0';
    block_cursor = conf_value(text, "templeos_cursor", 1);
    fb_set_mouse_visible(conf_value(text, "mouse_cursor", 1));
}

/* "mouse -cursor = ..." : apply and remember. */
void cursor_set_mouse(int visible)
{
    char text[64];
    int n = 0;
    const char* a = "templeos_cursor=";
    const char* b = "\nmouse_cursor=";

    fb_set_mouse_visible(visible);
    while (*a) text[n++] = *a++;
    text[n++] = block_cursor ? '1' : '0';
    while (*b) text[n++] = *b++;
    text[n++] = visible ? '1' : '0';
    text[n++] = '\n';
    (void)fs_write_binary_path(CURSOR_CONF, (const unsigned char*)text,
                               (unsigned int)n);
}

static void cell_under(int col, int row, uint32_t* ch, unsigned char* color)
{
    int last = line_count - 1 - view_offset;
    int first = last - (HEIGHT - 1);
    int logical;

    if (first < 0) first = 0;
    logical = first + row;
    *ch = ' ';
    *color = TERM_COLOR_LIGHT_GRAY;
    if (logical >= 0 && logical < line_count) {
        uint32_t cell = line_buffer[(line_start + logical) % SCROLLBACK_LINES][col];
        *ch = cell & 0xFFFFu;
        *color = terminal_cell_color(logical, col, (unsigned char)(cell >> 16));
    }
}

static void paint(int col, int row, int lit)
{
    uint32_t ch;
    unsigned char color;

    cell_under(col, row, &ch, &color);
    if (lit)    /* black glyph on a yellow block */
        color = (unsigned char)(TERM_COLOR_YELLOW << 4);
    term_draw_cell_mode(col, row, ch, color);
}

void terminal_cursor_at(int col, int screen_row)
{
    if (col < 0 || col >= WIDTH || screen_row < 0 || screen_row >= HEIGHT)
        return;
    if (!ready) cursor_load_config();

    /* wipe the block where it was before */
    if (at_col >= 0 && (at_col != col || at_row != screen_row) && !fb_graphics_mode)
        paint(at_col, at_row, 0);
    at_col = col;
    at_row = screen_row;

    /* the block needs an opaque background: not available over graphics */
    if (!block_cursor || fb_graphics_mode) {
        term_draw_cell_mode(col, screen_row, '_', TERM_COLOR_WHITE);
        return;
    }
    phase = 0;
    phase_ms = timer_ms();
    paint(col, screen_row, 1);
}

/* The cursor's line was scrolled out of view. */
void terminal_cursor_hide(void)
{
    at_col = at_row = -1;
}

void cursor_input_begin(void)
{
    if (input_depth++ == 0 && !gui_term_capture) {
        cursor_load_config();       /* picks up edits of cursor.conf */
        if (line_count > 0 && cursor_col < WIDTH && view_offset == 0)
            terminal_cursor_at(cursor_col, terminal_cursor_row());
    }
}

void cursor_input_end(void)
{
    if (input_depth > 0) input_depth--;
}

/* Called whenever the keyboard is polled. */
void cursor_service(void)
{
    static int busy;

    if (busy || !fb_is_available()) return;
    busy = 1;

    if (input_depth > 0 && block_cursor && !gui_term_capture && !fb_graphics_mode &&
        at_col >= 0 && timer_ms() - phase_ms >= 290) { // 1000
        phase ^= 1;
        phase_ms = timer_ms();
        paint(at_col, at_row, phase == 0);
    }
    if (ready)
        fb_draw_cursor(mouse_x(), mouse_y());   /* no-op if nothing changed */
    busy = 0;
}
