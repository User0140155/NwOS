#include "../../../drivers/mouse.h"
#include "nwos_internal.h"
#include "../Apps/godkeys/godkeys.h"

void history_add_command(const char* cmd)
{
    if (cmd == 0 || cmd[0] == '\0') return;

    if (history_count > 0 && strcmp(cmd_history[history_count - 1], cmd) == 0)
        return;

    if (history_count < MAX_HISTORY_COMMANDS)
    {
        strcpy(cmd_history[history_count++], cmd);
    }
    else
    {
        for (int i = 0; i < MAX_HISTORY_COMMANDS - 1; i++)
        {
            strcpy(cmd_history[i], cmd_history[i + 1]);
        }
        strcpy(cmd_history[MAX_HISTORY_COMMANDS - 1], cmd);
    }

    history_pos = history_count;
    history_save();
}

extern int gui_term_capture;
void nwo_vm_request_cancel(void);
extern int gui_term_interactive;

typedef struct
{
    int base_lines;
    int prompt_cols;
} input_view_t;

static void input_view_begin(input_view_t* view)
{
    if (line_count <= 0)
        terminal_new_line();

    view->base_lines = line_count;
    view->prompt_cols = cursor_col;

    if (view->base_lines < 1)
        view->base_lines = 1;

    if (view->prompt_cols < 0 || view->prompt_cols >= WIDTH)
        view->prompt_cols = 0;

    view_offset = 0;
}

static void input_set_cell(int logical_line, int col, uint32_t c)
{
    int physical;

    if (logical_line < 0 || logical_line >= line_count ||
        col < 0 || col >= WIDTH)
        return;

    physical = (line_start + logical_line) % SCROLLBACK_LINES;
    line_buffer[physical][col] =
        (c & 0xFFFFu) | ((uint32_t)text_color << 16);
}

static void input_clear_line(int logical_line, int start_col)
{
    int physical;
    int col;

    if (logical_line < 0 || logical_line >= line_count)
        return;

    if (start_col < 0)
        start_col = 0;

    physical = (line_start + logical_line) % SCROLLBACK_LINES;
    for (col = start_col; col < WIDTH; col++)
        line_buffer[physical][col] =
            (uint32_t)' ' | ((uint32_t)text_color << 16);
}

/* Move the prompt and its wrapped continuation lines to a new logical line
 * while the scrollback is full. Moving down is needed after the user deletes
 * enough text to need fewer rows; overlapping destinations are copied from
 * the bottom up so no input line is lost. */
static void input_move_group_down(int base, int new_base, int lines)
{
    int line;
    int col;

    for (line = lines - 1; line >= 0; line--)
    {
        int src = (line_start + base + line) % SCROLLBACK_LINES;
        int dst = (line_start + new_base + line) % SCROLLBACK_LINES;

        for (col = 0; col < WIDTH; col++)
            line_buffer[dst][col] = line_buffer[src][col];
    }

    for (line = base; line < new_base; line++)
        input_clear_line(line, 0);
}

/* Redraw the prompt plus the editable command text. The terminal cursor is
 * always drawn on its last line, so it is suppressed here and the real editing
 * cursor is drawn on the line that actually contains it. This keeps wrapped
 * commands editable, including characters before the insertion point. */
static void input_redraw(input_view_t* view, const char* buffer,
                         int length, int cursor)
{
    int base = view->base_lines - 1;
    int max_cell = view->prompt_cols + cursor;
    int nlines;
    int needed;
    int cursor_abs;
    int cursor_line;
    int cursor_pos;
    int last;
    int first;
    int old_first;
    int old_count;
    int draw_last;
    int screen_row;
    int saved_cursor;
    int moved = 0;
    int i;
    int logical;

    old_count = line_count;
    last = old_count > 0 ? old_count - 1 : 0;
    old_first = last - (HEIGHT - 1);
    if (old_first < 0)
        old_first = 0;

    if (length > 0)
    {
        int text_last = view->prompt_cols + length - 1;
        if (text_last > max_cell)
            max_cell = text_last;
    }

    nlines = 1 + max_cell / WIDTH;

    if (line_count < SCROLLBACK_LINES &&
        base + nlines <= SCROLLBACK_LINES)
    {
        needed = base + nlines;
        if (needed < 1)
            needed = 1;
        if (needed > SCROLLBACK_LINES)
            needed = SCROLLBACK_LINES;

        while (line_count < needed)
            terminal_new_line();
    }
    else
    {
        /* The scrollback is (or is about to become) full. Keep the whole
         * input group at the bottom so a wrapped command never runs past the
         * last buffer row. */
        int new_base;

        while (line_count < SCROLLBACK_LINES)
            terminal_new_line();

        new_base = SCROLLBACK_LINES - nlines;

        if (new_base < 0)
            new_base = 0;

        if (new_base < base)
        {
            int delta = base - new_base;

            line_start = (line_start + delta) % SCROLLBACK_LINES;
            base = new_base;
            view->base_lines = base + 1;
            moved = 1;
        }
        else if (new_base > base)
        {
            input_move_group_down(base, new_base, nlines);
            base = new_base;
            view->base_lines = base + 1;
            moved = 1;
        }

        needed = line_count;
    }

    for (logical = base; logical < line_count; logical++)
        input_clear_line(logical,
                         (logical == base) ? view->prompt_cols : 0);

    if (line_count > needed)
        line_count = needed;

    for (i = 0; i < length; i++)
    {
        int cell = view->prompt_cols + i;
        input_set_cell(base + cell / WIDTH, cell % WIDTH,
                       (unsigned char)buffer[i]);
    }

    last = line_count - 1;
    first = last - (HEIGHT - 1);
    if (first < 0)
        first = 0;

    if (first != old_first || moved)
    {
        /* The viewport scrolled, so every visible row may have moved. */
        saved_cursor = cursor_col;
        cursor_col = WIDTH; /* suppress render_view's last-line cursor */
        render_view();
        cursor_col = saved_cursor;
    }
    else
    {
        /* Input only touches the prompt line and any wrapped continuation
         * lines, so repaint just those rows instead of the whole screen. */
        draw_last = old_count > line_count ? old_count : line_count;

        for (logical = base; logical < draw_last; logical++)
        {
            screen_row = logical - first;

            if (screen_row < 0 || screen_row >= HEIGHT)
                continue;

            if (logical < line_count)
                terminal_draw_row(logical, screen_row);
            else
                terminal_draw_blank_row(screen_row);
        }
    }

    cursor_abs = view->prompt_cols + cursor;
    cursor_line = base + cursor_abs / WIDTH;
    cursor_pos = cursor_abs % WIDTH;

    screen_row = cursor_line - first;
    if (screen_row >= 0 && screen_row < HEIGHT)
        terminal_cursor_at(cursor_pos, screen_row);

    /* Keep the global column plausible for callers that print immediately. */
    cursor_col = cursor_pos;
}

static void input_load_history(input_view_t* view, char* buffer,
                               int max, int* length, int* cursor)
{
    int i = 0;

    while (cmd_history[history_pos][i] != '\0' && i < max - 1)
    {
        buffer[i] = cmd_history[history_pos][i];
        i++;
    }

    buffer[i] = '\0';
    *length = i;
    *cursor = i;
    input_redraw(view, buffer, *length, *cursor);
}

static void input_insert(char* buffer, int max, int* length, int* cursor,
                         const char* text, int count)
{
    int i;

    for (i = 0; i < count; i++)
    {
        int at;

        if (*length >= max - 1)
            break;

        at = *cursor;
        for (int j = *length; j > at; j--)
            buffer[j] = buffer[j - 1];

        buffer[at] = text[i];
        (*length)++;
        (*cursor)++;
    }

    buffer[*length] = '\0';
}

static void input_delete_before(char* buffer, int* length, int* cursor)
{
    int i;

    if (*cursor <= 0)
        return;

    for (i = *cursor - 1; i < *length - 1; i++)
        buffer[i] = buffer[i + 1];

    (*length)--;
    (*cursor)--;
    buffer[*length] = '\0';
}

static void input_delete_at(char* buffer, int* length, int* cursor)
{
    int i;

    if (*cursor >= *length)
        return;

    for (i = *cursor; i < *length - 1; i++)
        buffer[i] = buffer[i + 1];

    (*length)--;
    buffer[*length] = '\0';
}

/* Wait for a key; meanwhile the mouse wheel scrolls through the history. */
int read_line_key(void)
{
    int key;

    while ((key = keyboard_pollkey()) == KEY_NONE)
    {
        if (keyboard_take_ctrl_c()) return 3;

        int wheel = mouse_take_wheel() * 3;
        for (; wheel > 0; wheel--) scroll_view_up();
        for (; wheel < 0; wheel++) scroll_view_down();
        __asm__ volatile ("pause");
    }
    if (key == 3) (void)keyboard_take_ctrl_c();
    return key;
}

static void read_line_edit(char* buffer, int max)
{
    if (gui_term_capture)
    {
        int interactive_len = 0;

        if (max > 0)
            buffer[0] = '\0';

        if (!gui_term_interactive)
            return;

        gui_term_flush();

        while (1)
        {
            int key = keyboard_getkey();

            if (key == 3)
            {
                putchar_os('^');
                putchar_os('C');
                putchar_os('\n');
                buffer[0] = '\0';
                return;
            }
            if (key == KEY_ENTER)
            {
                buffer[interactive_len] = '\0';
                putchar_os('\n');
                return;
            }
            if (key == KEY_BACKSPACE)
            {
                if (interactive_len > 0)
                {
                    interactive_len--;
                    buffer[interactive_len] = '\0';
                    putchar_os('\b');
                }
                continue;
            }
            if (key == KEY_TAB)
            {
                while ((interactive_len & 3) != 0 &&
                       interactive_len < max - 1)
                {
                    buffer[interactive_len++] = ' ';
                    putchar_os(' ');
                }
                continue;
            }
            if (key >= 32 && key <= 126 && interactive_len < max - 1)
            {
                buffer[interactive_len++] = (char)key;
                putchar_os((char)key);
            }
        }
    }

    input_view_t view;
    int length = 0;
    int cursor = 0;
    char spaces[4] = { ' ', ' ', ' ', ' ' };

    terminal_flush_output();

    if (max > 0)
        buffer[0] = '\0';

    history_pos = history_count;
    input_view_begin(&view);

    while (1)
    {
        int key = read_line_key();

        int god = godkeys_kind(key, keyboard_get_last_event_modifiers());

        if (god == GODKEY_WORDS)
        {
            /* F7 / Alt+7: insert random words at the cursor */
            char words[96];
            int room = max - 1 - length;
            int n = 0;

            godkeys_phrase(words, room + 1 < (int)sizeof(words) ? room + 1
                                                             : (int)sizeof(words));
            while (words[n]) n++;
            if (n > 0)
            {
                input_insert(buffer, max, &length, &cursor, words, n);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (god == GODKEY_SONG && console_passage_hotkey_enabled)
        {
            /* Shift+F7 / Alt+8: the song; the typed line is kept */
            buffer[length] = '\0';
            putchar_os('\n');
            godkeys_song();
            set_color(prompt_color);
            print_shell_p();
            input_view_begin(&view);
            set_color(base_color);
            cursor = length;
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_TAB)
        {
            input_insert(buffer, max, &length, &cursor, spaces, 4);
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_ENTER)
        {
            buffer[length] = '\0';

            /* Put the cursor after the command before printing the newline,
             * otherwise a cursor left in the middle would overwrite output. */
            cursor = length;
            input_redraw(&view, buffer, length, cursor);
            putchar_os('\n');

            if (length > 0)
            {
                history_add_command(buffer);
            }
            return;
        }

        if (key == 3)
        {
            /* Ctrl+C drops the line, and stops the program that asked for it */
            cursor = length;
            input_redraw(&view, buffer, length, cursor);
            putchar_os('^');
            putchar_os('C');
            putchar_os('\n');
            if (max > 0)
                buffer[0] = '\0';
            nwo_vm_request_cancel();
            return;
        }

        if (key == KEY_BACKSPACE)
        {
            if (cursor > 0)
            {
                input_delete_before(buffer, &length, &cursor);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_DELETE)
        {
            if (cursor < length)
            {
                input_delete_at(buffer, &length, &cursor);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_LEFT)
        {
            if (cursor > 0)
            {
                cursor--;
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_RIGHT)
        {
            if (cursor < length)
            {
                cursor++;
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_HOME)
        {
            if (cursor != 0)
            {
                cursor = 0;
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_END)
        {
            if (cursor != length)
            {
                cursor = length;
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_UP)
        {
            if (history_count > 0 && history_pos > 0)
            {
                history_pos--;
                input_load_history(&view, buffer, max, &length, &cursor);
            }
            continue;
        }

        if (key == KEY_DOWN)
        {
            if (history_count > 0 && history_pos < history_count)
            {
                history_pos++;

                if (history_pos < history_count)
                {
                    input_load_history(&view, buffer, max, &length, &cursor);
                }
                else
                {
                    buffer[0] = '\0';
                    length = 0;
                    cursor = 0;
                    input_redraw(&view, buffer, length, cursor);
                }
            }
            continue;
        }

        if (key > 0 && key < 256)
        {
            if (length < max - 1)
            {
                char ch = (char)key;
                input_insert(buffer, max, &length, &cursor, &ch, 1);
                input_redraw(&view, buffer, length, cursor);
            }
        }
    }
}

/* The text cursor blinks only while a line is being typed. */
void read_line(char* buffer, int max)
{
    cursor_input_begin();
    read_line_edit(buffer, max);
    cursor_input_end();
}
