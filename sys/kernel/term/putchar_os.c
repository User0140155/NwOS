#include "nwos_internal.h"
#include "../fb.h"

extern int gui_term_capture;
void gui_term_putc(uint32_t c);
void gui_term_clear(void);
unsigned long long timer_ms(void);

/* A full-screen repaint is only needed when the text scrolled.  During a
 * burst (cat, ls -R, build logs) coalesce those repaints so the CPU spends
 * its time producing text instead of redrawing the whole viewport. */
static unsigned long long scroll_render_ms = 0;
static int scroll_render_pending = 0;
static int terminal_output_depth = 0;
static int terminal_output_cursor_dirty = 0;

static void terminal_update_cursor(void)
{
    if (terminal_output_depth > 0)
    {
        terminal_output_cursor_dirty = 1;
        return;
    }
    terminal_draw_cursor();
}

void terminal_output_begin(void)
{
    terminal_output_depth++;
}

void terminal_output_end(void)
{
    if (terminal_output_depth <= 0)
        return;

    terminal_output_depth--;
    if (terminal_output_depth == 0)
    {
        int had_pending_scroll = scroll_render_pending;
        if (had_pending_scroll)
            terminal_flush_output();

        if (terminal_output_cursor_dirty)
        {
            terminal_output_cursor_dirty = 0;
            if (!had_pending_scroll)
                terminal_draw_cursor();
        }
    }
}

static void terminal_request_scroll_render(void)
{
    unsigned long long now = timer_ms();

    if (scroll_render_ms != 0 && now - scroll_render_ms < 40)
    {
        scroll_render_pending = 1;
        return;
    }

    scroll_render_ms = now;
    scroll_render_pending = 0;
    render_view();
}

void terminal_flush_output(void)
{
    if (!scroll_render_pending)
        return;

    scroll_render_pending = 0;
    scroll_render_ms = timer_ms();
    render_view();
}

void clear(void)
{
    if (gui_term_capture)
    {
        gui_term_clear();
        return;
    }

    fb_graphics_mode = 0;
    /* otherwise text keeps going into the un-presented buffer: frozen screen */
    fb_backbuffer_end();

    line_start = 0;
    line_count = 0;
    view_offset = 0;
    cursor_col = 0;

    fb_clear(0x000000);
    terminal_new_line();

    terminal_display_initialized = fb_is_available();
    terminal_draw_cursor();
}
void scroll_view_up(void)
{
    int max_offset = line_count > HEIGHT ? line_count - HEIGHT : 0;

    if (view_offset < max_offset)
    {
        view_offset++;
        render_view();
    }
}
void scroll_view_down(void)
{
    if (view_offset > 0)
    {
        view_offset--;
        render_view();
    }
}
void putchar_os(uint32_t c)
{
#if NWOS_DEBUG_SERIAL
    if (c < 0x80)
        debug_serial_putc((char)c);
    else if (c < 0x800)
    {
        debug_serial_putc((char)(0xC0 | (c >> 6)));
        debug_serial_putc((char)(0x80 | (c & 0x3F)));
    }
    else
    {
        debug_serial_putc((char)(0xE0 | (c >> 12)));
        debug_serial_putc((char)(0x80 | ((c >> 6) & 0x3F)));
        debug_serial_putc((char)(0x80 | (c & 0x3F)));
    }
#endif

    if (gui_term_capture)
    {
        gui_term_putc(c);
        return;
    }

    terminal_prepare_output();

    int force_render = (view_offset != 0);
    int old_line = terminal_current_line_index();
    view_offset = 0;
    int row = terminal_cursor_row();

    if (c == '\n')
    {
        int old_count = line_count;
        int old_col = cursor_col;

        if (!force_render && fb_is_available() && old_col < WIDTH)
            terminal_draw_stored_cell(old_line, old_col, row);

        terminal_new_line();

        if (fb_is_available())
        {
            if (force_render)
                render_view();
            else if (old_count >= HEIGHT)
                terminal_request_scroll_render();
            else
            {
                terminal_draw_row(old_count, old_count);
                terminal_update_cursor();
            }
        }
        return;
    }

    if (c == '\r')
    {
        int old_col = cursor_col;
        if (!force_render && fb_is_available() && old_col < WIDTH)
            terminal_draw_stored_cell(old_line, old_col, row);

        cursor_col = 0;
        if (fb_is_available())
        {
            if (force_render)
                render_view();
            else
                terminal_update_cursor();
        }
        return;
    }

    if (c == '\b')
    {
        if (cursor_col > 0)
        {
            cursor_col--;
            terminal_set_cell(cursor_col, ' ');

            if (fb_is_available())
            {
                if (force_render)
                    render_view();
                else
                {
                    term_draw_cell_mode(cursor_col, row, ' ', text_color);
                    terminal_update_cursor();
                }
            }
        }
        else if (force_render && fb_is_available())
        {
            render_view();
        }
        return;
    }

    if (cursor_col >= WIDTH)
    {
        int old_count = line_count;
        terminal_new_line();
        if (fb_is_available())
        {
            if (old_count >= HEIGHT)
                terminal_request_scroll_render();
            else
            {
                terminal_draw_row(old_count, old_count);
                terminal_update_cursor();
            }
        }
        row = terminal_cursor_row();
    }

    int old_col = cursor_col;
    terminal_set_cell(old_col, c);
    cursor_col++;

    if (cursor_col >= WIDTH)
    {
        int old_count = line_count;
        terminal_new_line();

        if (fb_is_available())
        {
            if (force_render)
                render_view();
            else if (old_count >= HEIGHT)
                terminal_request_scroll_render();
            else
            {
                terminal_draw_row(old_count, old_count);
                terminal_update_cursor();
            }
        }
        return;
    }

    if (fb_is_available())
    {
        if (force_render)
            render_view();
        else
        {
            term_draw_cell_mode(old_col, row, c, text_color);
            terminal_update_cursor();
        }
    }
}
