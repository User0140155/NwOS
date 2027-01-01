#include "../../../drivers/mouse.h"
#include "nwos_internal.h"
#include "../Apps/godkeys/godkeys.h"
#include "clipboard.h"

void history_add_command(const char* cmd)
{
    if (cmd == 0 || cmd[0] == '\0') return;

    /* a very long line is not kept: recalling a cut one would be a trap */
    int len = 0;
    while (cmd[len] != '\0' && len < MAX_CMD_LENGTH) len++;
    if (len >= MAX_CMD_LENGTH) return;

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

#define INPUT_CAP   65536               /* one input, typed or pasted */
#define INPUT_ROWS  (SCROLLBACK_LINES - 1)

static uint8_t input_gen[INPUT_CAP];    /* 1 = made by F7: green, ignored */
static char    input_draft[INPUT_CAP];  /* kept while browsing history */
static uint8_t input_draft_gen[INPUT_CAP];

typedef struct
{
    int base;               /* logical line of the input's first row */
    int prompt_cols;
    int top;                /* first input row shown (only for huge input) */
    int max;                /* capacity of the caller's buffer */
    uint32_t prompt[WIDTH]; /* the prompt row as it was */
} input_view_t;

static void input_view_begin(input_view_t* view)
{
    int x, physical;

    if (line_count <= 0)
        terminal_new_line();

    view->base = line_count - 1;
    view->prompt_cols = cursor_col;
    view->top = 0;

    if (view->prompt_cols < 0 || view->prompt_cols >= WIDTH)
        view->prompt_cols = 0;

    physical = (line_start + view->base) % SCROLLBACK_LINES;
    for (x = 0; x < WIDTH; x++)
        view->prompt[x] = line_buffer[physical][x];

    view_offset = 0;
}

/* Where text index `at` sits: row from the prompt row, and column. */
static void input_place(const input_view_t* view, const char* buffer, int at,
                        int* row, int* col)
{
    int r = 0, c = view->prompt_cols, i;

    for (i = 0; i < at; i++)
    {
        if (buffer[i] == '\n' || ++c >= WIDTH)
        {
            r++;
            c = 0;
        }
    }
    *row = r;
    *col = c;
}

/* The index in `row` that is closest to column `col`. */
static int input_index_at(const input_view_t* view, const char* buffer,
                          int length, int row, int col)
{
    int r = 0, c = view->prompt_cols, i, best = -1;

    for (i = 0; i <= length; i++)
    {
        if (r == row && (best < 0 || c <= col))
            best = i;
        if (r > row || i == length)
            break;
        if (buffer[i] == '\n' || ++c >= WIDTH)
        {
            r++;
            c = 0;
        }
    }
    return best < 0 ? length : best;
}

/* Redraw the prompt plus the editable text. The input may span any number of
 * rows (wrapping and Shift+Enter) and the cursor may be on any of them. */
static void input_redraw(input_view_t* view, const char* buffer,
                         int length, int cursor)
{
    int end_row, end_col, cur_row, cur_col;
    int rows, needed, r, c, i, x;
    int old_count = line_count, old_start = line_start, old_view = view_offset;
    int last, first, saved_cursor;

    terminal_select_clear();
    input_place(view, buffer, length, &end_row, &end_col);
    input_place(view, buffer, cursor, &cur_row, &cur_col);

    rows = end_row + 1;
    if (rows > INPUT_ROWS) rows = INPUT_ROWS;
    if (cur_row < view->top) view->top = cur_row;
    if (cur_row >= view->top + rows) view->top = cur_row - rows + 1;
    if (view->top > end_row + 1 - rows) view->top = end_row + 1 - rows;

    /* a full scrollback gives up its oldest lines */
    needed = view->base + rows;
    if (needed > SCROLLBACK_LINES)
    {
        int delta = needed - SCROLLBACK_LINES;

        line_start = (line_start + delta) % SCROLLBACK_LINES;
        line_count -= delta;
        view->base -= delta;
        needed -= delta;
    }
    while (line_count < needed)
        terminal_new_line();
    line_count = needed;

    for (r = 0; r < rows; r++)
    {
        int physical = (line_start + view->base + r) % SCROLLBACK_LINES;

        for (x = 0; x < WIDTH; x++)
            line_buffer[physical][x] =
                (uint32_t)' ' | ((uint32_t)text_color << 16);
    }
    if (view->top == 0)
    {
        int physical = (line_start + view->base) % SCROLLBACK_LINES;

        for (x = 0; x < view->prompt_cols; x++)
            line_buffer[physical][x] = view->prompt[x];
    }

    r = 0;
    c = view->prompt_cols;
    for (i = 0; i < length; i++)
    {
        int shown = r - view->top;

        if (buffer[i] != '\n' && shown >= 0 && shown < rows)
        {
            int physical = (line_start + view->base + shown) % SCROLLBACK_LINES;
            uint32_t color = input_gen[i] ? TERM_COLOR_LIGHT_GREEN : text_color;

            line_buffer[physical][c] =
                (uint32_t)(unsigned char)buffer[i] | (color << 16);
        }
        if (buffer[i] == '\n' || ++c >= WIDTH)
        {
            r++;
            c = 0;
        }
    }

    term_input_line = view->base + cur_row - view->top;
    term_input_col = cur_col;

    /* keep the cursor's row on screen */
    {
        int below = line_count - 1 - term_input_line;

        if (view_offset > below) view_offset = below;
        if (below - view_offset > HEIGHT - 1) view_offset = below - (HEIGHT - 1);
        if (end_row + 1 <= HEIGHT || cur_row >= end_row - (HEIGHT - 1))
            view_offset = 0;
    }

    saved_cursor = cursor_col;
    cursor_col = WIDTH;             /* no cursor on the last line */
    last = line_count - 1 - view_offset;
    first = last - (HEIGHT - 1);
    if (first < 0) first = 0;

    if (line_count != old_count || line_start != old_start ||
        view_offset != old_view)
        render_view();
    else
        for (i = view->base; i < line_count; i++)
            if (i - first >= 0 && i - first < HEIGHT)
                terminal_draw_row(i, i - first);
    cursor_col = saved_cursor;

    if (term_input_line - first >= 0 && term_input_line - first < HEIGHT)
        terminal_cursor_at(cur_col, term_input_line - first);
    else
        terminal_cursor_hide();

    /* Keep the global column plausible for callers that print immediately. */
    cursor_col = cur_col;
}

static void input_insert(input_view_t* view, char* buffer, int* length,
                         int* cursor, const char* text, int count, int gen)
{
    int room = view->max - 1 - *length;
    int i;

    if (count > room)
        count = room;
    if (count <= 0)
        return;

    for (i = *length - 1; i >= *cursor; i--)
    {
        buffer[i + count] = buffer[i];
        input_gen[i + count] = input_gen[i];
    }
    for (i = 0; i < count; i++)
    {
        buffer[*cursor + i] = text[i];
        input_gen[*cursor + i] = (uint8_t)gen;
    }
    *length += count;
    *cursor += count;
    buffer[*length] = '\0';
}

static void input_delete_at(char* buffer, int* length, int at)
{
    int i;

    if (at < 0 || at >= *length)
        return;

    for (i = at; i < *length - 1; i++)
    {
        buffer[i] = buffer[i + 1];
        input_gen[i] = input_gen[i + 1];
    }
    (*length)--;
    buffer[*length] = '\0';
}

static void input_paste(input_view_t* view, char* buffer, int* length,
                        int* cursor)
{
    static char clean[CLIPBOARD_CAP];
    unsigned int size, i;
    const char* clip = clipboard_get(&size);
    int n = 0;

    for (i = 0; i < size; i++)
    {
        char c = clip[i];

        if (c == '\n' && !console_multiline_enabled)
            break;
        if (c == '\t')
            c = ' ';
        if (c == '\n' || (c >= 32 && c < 127))
            clean[n++] = c;
    }
    input_insert(view, buffer, length, cursor, clean, n, 0);
}

/* Drop the generated words: only what the user typed is the answer. */
static void input_strip_generated(char* buffer, int length)
{
    int in, out = 0, dropped = 0, any = 0;

    for (in = 0; in < length; in++)
    {
        if (input_gen[in])
        {
            dropped = 1;
            continue;
        }
        if (dropped && out > 0 && buffer[out - 1] != ' ' &&
            buffer[out - 1] != '\n' && buffer[in] != ' ' && buffer[in] != '\n')
            buffer[out++] = ' ';
        dropped = 0;
        buffer[out++] = buffer[in];
    }
    buffer[out] = '\0';

    for (in = 0; in < out; in++)
        if (buffer[in] != ' ' && buffer[in] != '\n')
            any = 1;
    if (!any && length > 0)
    {
        for (in = 0; in < length; in++)
            if (input_gen[in])
            {
                buffer[0] = '\0';   /* nothing but words and blanks */
                return;
            }
    }
}

static void input_load_history(input_view_t* view, char* buffer,
                               int* length, int* cursor)
{
    int i = 0;

    while (cmd_history[history_pos][i] != '\0' && i < view->max - 1)
    {
        buffer[i] = cmd_history[history_pos][i];
        input_gen[i] = 0;
        i++;
    }

    buffer[i] = '\0';
    *length = i;
    *cursor = i;
    input_redraw(view, buffer, *length, *cursor);
}

/* ---- the mouse ------------------------------------------------------ */

static int select_down;                 /* left button held */
static int select_line, select_col;     /* where the drag started */

static void select_redraw(void)
{
    int last = line_count - 1 - view_offset;
    int first = last - (HEIGHT - 1);
    int row;

    if (first < 0) first = 0;
    for (row = 0; row < HEIGHT && first + row < line_count; row++)
        terminal_draw_row(first + row, row);
}

static void select_service(void)
{
    static unsigned long long scrolled_at;
    static int end_line, end_col;
    int w = (int)fb_get_width(), h = (int)fb_get_height();
    int down, col, row, last, first, line, my;

    if (!fb_is_available() || fb_graphics_mode || w <= 0 || h <= 0 ||
        line_count <= 0)
        return;

    down = mouse_buttons() & 1;
    if (!down)
    {
        select_down = 0;
        return;
    }

    my = mouse_y();
    col = mouse_x() * WIDTH / w;
    row = my * HEIGHT / h;
    if (col >= WIDTH) col = WIDTH - 1;
    if (row >= HEIGHT) row = HEIGHT - 1;

    /* dragging against the top or bottom edge scrolls */
    if (select_down && (my <= 2 || my >= h - 3) &&
        timer_ms() - scrolled_at >= 60)
    {
        scrolled_at = timer_ms();
        if (my <= 2) scroll_view_up();
        else scroll_view_down();
    }

    last = line_count - 1 - view_offset;
    first = last - (HEIGHT - 1);
    if (first < 0) first = 0;
    line = first + row;
    if (line > line_count - 1) line = line_count - 1;

    if (!select_down)
    {
        select_down = 1;
        select_line = end_line = line;
        select_col = end_col = col;
        if (terminal_select_active())
        {
            terminal_select_clear();    /* a click drops the selection */
            select_redraw();
        }
        return;
    }
    if (line != end_line || col != end_col)
    {
        end_line = line;
        end_col = col;
        terminal_select_set(select_line, select_col, line, col);
        select_redraw();
    }
}

/* Wait for a key; meanwhile the mouse wheel scrolls through the history
 * and the left button selects text, which Ctrl+C copies. */
int read_line_key(void)
{
    int key;

    for (;;)
    {
        key = keyboard_pollkey();

        if (key == 3 && terminal_select_active())
        {
            (void)keyboard_take_ctrl_c();
            terminal_select_copy();
            terminal_select_clear();
            select_redraw();
            continue;
        }
        if (key != KEY_NONE)
            break;
        if (keyboard_take_ctrl_c()) return 3;

        int wheel = mouse_take_wheel() * 3;
        for (; wheel > 0; wheel--) scroll_view_up();
        for (; wheel < 0; wheel++) scroll_view_down();
        select_service();
        __asm__ volatile ("pause");
    }
    if (key == 3) (void)keyboard_take_ctrl_c();
    if (terminal_select_active())
    {
        terminal_select_clear();
        select_redraw();
    }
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
    int have_draft = 0;

    terminal_flush_output();

    if (max <= 0)
        return;
    if (max > INPUT_CAP)
        max = INPUT_CAP;
    buffer[0] = '\0';

    history_pos = history_count;
    input_view_begin(&view);
    view.max = max;
    term_input_line = view.base;
    term_input_col = view.prompt_cols;
    terminal_select_clear();
    select_down = 0;

    while (1)
    {
        int key = read_line_key();
        uint8_t modifiers = keyboard_get_last_event_modifiers();
        int god = godkeys_kind(key, modifiers);
        int row, col, end_row, end_col;

        if (god == GODKEY_WORDS)
        {
            /* F7 / Alt+7: random words, shown green and not executed */
            char words[96];
            int n = 0;

            godkeys_phrase(words, (int)sizeof(words));
            while (words[n]) n++;
            if (n <= max - 1 - length)
            {
                input_insert(&view, buffer, &length, &cursor, words, n, 1);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (god == GODKEY_SONG && console_passage_hotkey_enabled)
        {
            /* Shift+F7 / Alt+8: the song; the typed line is kept */
            input_redraw(&view, buffer, length, length);
            term_input_line = -1;
            terminal_cursor_hide();
            input_place(&view, buffer, length, &end_row, &end_col);
            cursor_col = end_col;
            putchar_os('\n');
            godkeys_song();
            set_color(prompt_color);
            print_shell_p();
            set_color(base_color);
            input_view_begin(&view);
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_TAB)
        {
            input_insert(&view, buffer, &length, &cursor, "    ", 4, 0);
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == 22)                          /* Ctrl+V */
        {
            input_paste(&view, buffer, &length, &cursor);
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_ENTER && console_multiline_enabled &&
            (modifiers & (KEY_MOD_LSHIFT | KEY_MOD_RSHIFT)))
        {
            input_insert(&view, buffer, &length, &cursor, "\n", 1, 0);
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_ENTER || key == 3)
        {
            /* Put the cursor after the text before printing the newline,
             * otherwise a cursor left in the middle would overwrite output. */
            input_redraw(&view, buffer, length, length);
            input_place(&view, buffer, length, &end_row, &end_col);
            term_input_line = -1;
            terminal_cursor_hide();
            terminal_draw_row(line_count - 1,
                              line_count > HEIGHT ? HEIGHT - 1 : line_count - 1);
            cursor_col = end_col;

            if (key == 3)
            {
                /* Ctrl+C drops the input, and stops the program that asked */
                putchar_os('^');
                putchar_os('C');
                putchar_os('\n');
                buffer[0] = '\0';
                nwo_vm_request_cancel();
                return;
            }

            putchar_os('\n');
            input_strip_generated(buffer, length);
            if (buffer[0] != '\0')
                history_add_command(buffer);
            return;
        }

        if (key == KEY_BACKSPACE)
        {
            if (cursor > 0)
            {
                input_delete_at(buffer, &length, --cursor);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_DELETE)
        {
            if (cursor < length)
            {
                input_delete_at(buffer, &length, cursor);
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_LEFT || key == KEY_RIGHT)
        {
            int to = cursor + (key == KEY_LEFT ? -1 : 1);

            if (to >= 0 && to <= length)
            {
                cursor = to;
                input_redraw(&view, buffer, length, cursor);
            }
            continue;
        }

        if (key == KEY_HOME || key == KEY_END)
        {
            if (key == KEY_HOME)
                while (cursor > 0 && buffer[cursor - 1] != '\n') cursor--;
            else
                while (cursor < length && buffer[cursor] != '\n') cursor++;
            input_redraw(&view, buffer, length, cursor);
            continue;
        }

        if (key == KEY_UP)
        {
            input_place(&view, buffer, cursor, &row, &col);
            if (row > 0)
            {
                cursor = input_index_at(&view, buffer, length, row - 1, col);
                input_redraw(&view, buffer, length, cursor);
            }
            else if (history_count > 0 && history_pos > 0)
            {
                if (history_pos == history_count)
                {
                    for (int i = 0; i <= length; i++) input_draft[i] = buffer[i];
                    for (int i = 0; i < length; i++)
                        input_draft_gen[i] = input_gen[i];
                    have_draft = 1;
                }
                history_pos--;
                input_load_history(&view, buffer, &length, &cursor);
            }
            continue;
        }

        if (key == KEY_DOWN)
        {
            input_place(&view, buffer, cursor, &row, &col);
            input_place(&view, buffer, length, &end_row, &end_col);
            if (row < end_row)
            {
                cursor = input_index_at(&view, buffer, length, row + 1, col);
                input_redraw(&view, buffer, length, cursor);
            }
            else if (history_count > 0 && history_pos < history_count)
            {
                history_pos++;

                if (history_pos < history_count)
                {
                    input_load_history(&view, buffer, &length, &cursor);
                }
                else
                {
                    length = 0;
                    while (have_draft && input_draft[length])
                    {
                        buffer[length] = input_draft[length];
                        input_gen[length] = input_draft_gen[length];
                        length++;
                    }
                    buffer[length] = '\0';
                    cursor = length;
                    input_redraw(&view, buffer, length, cursor);
                }
            }
            continue;
        }

        if (key >= 32 && key <= 126)
        {
            char ch = (char)key;

            input_insert(&view, buffer, &length, &cursor, &ch, 1, 0);
            input_redraw(&view, buffer, length, cursor);
        }
    }
}

char* shell_line_buffer(void)
{
    static char line[INPUT_CAP];
    return line;
}

/* The text cursor blinks only while a line is being typed. */
void read_line(char* buffer, int max)
{
    cursor_input_begin();
    read_line_edit(buffer, max);
    term_input_line = -1;
    terminal_select_clear();
    cursor_input_end();
}
