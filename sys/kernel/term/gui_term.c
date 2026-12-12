#include "nwos_internal.h"
#include "utf8.h"

int shell_execute(const char* command);
const char* fs_current_path(void);
void graphics_end(void);
void mouse_set_bounds(int width, int height);
int nwo_run_console(const char* filename);
int nwo_program_is_gui(const char* filename);
int nwo_default_window(const char* filename, const char* title);
void nwo_vm_cancel_begin(void);
void nwo_vm_cancel_end(void);
int nwo_vm_cancelled(void);
unsigned long long timer_ms(void);

#define GT_LINES 400
#define GT_COLS  118
#define GT_IN    120
#define GT_HIST  16
#define GT_TEXT_BYTES (GT_COLS * 4 + 1)

int gui_term_capture = 0;
int gui_term_interactive = 0;

static int gt_view_valid = 0;
static int gt_view_x = 0;
static int gt_view_y = 0;
static int gt_view_w = 0;
static int gt_view_h = 0;
static int gt_view_scroll = 0;
static int gt_dirty = 0;
static unsigned long long gt_last_render = 0;
static unsigned long long gt_last_char = 0;

/* Coalesce burst output: interactive typing still renders on the first key
 * after an idle period, while a command dumping thousands of lines repaints
 * only a few times and flushes once before the prompt reads input. */
#define GT_RENDER_MS 50
#define GT_IDLE_MS   80
static char gt_pending[GT_IN + 1];
static int gt_pending_valid = 0;

static char gt_text[GT_LINES][GT_TEXT_BYTES];
static unsigned int gt_rgb[GT_LINES];
static int gt_start = 0;
static int gt_count = 1;
static int gt_col = 0;

static int gt_phys(int logical)
{
    int index = gt_start + logical;

    if (index >= GT_LINES)
        index %= GT_LINES;

    return index;
}

static char* gt_line_text(int logical)
{
    return gt_text[gt_phys(logical)];
}

static unsigned int* gt_line_rgb(int logical)
{
    return &gt_rgb[gt_phys(logical)];
}

static char gt_in[GT_IN + 1];
static int gt_in_len = 0;
static int gt_in_pos = 0;
static char gt_hist[GT_HIST][GT_IN + 1];
static int gt_hist_n = 0;
static int gt_hist_pos = 0;
static char gt_edit_name[64];
static char gt_tmp[GT_TEXT_BYTES];
static int gt_key_calls = 0;
static int gt_inited = 0;

static const unsigned int gt_palette[16] = {
    0x00EAF6FF, 0x006FA8FF, 0x006EE79B, 0x0062E0E8,
    0x00FF8F8F, 0x00E59BFF, 0x00E8C56A, 0x00EAF6FF,
    0x008FB8D0, 0x008CC8FF, 0x007FE8B0, 0x008FF0F8,
    0x00FF8F8F, 0x00F0A8FF, 0x00FFE08A, 0x00FFFFFF
};

static void gt_reset(void)
{
    for (int i = 0; i < GT_LINES; i++)
    {
        gt_text[i][0] = '\0';
        gt_rgb[i] = 0;
    }
    gt_start = 0;
    gt_count = 1;
    gt_col = 0;
}

static void gt_init(void)
{
    if (gt_inited)
        return;
    gt_inited = 1;
    gt_reset();
    gt_in[0] = '\0';
    gt_in_len = 0;
    gt_in_pos = 0;
    gt_edit_name[0] = '\0';
}

static void gui_term_render(void);
void gui_term_tick(void);
static void gt_refuse(const char* why);

static void gt_newline(void)
{
    if (gt_count < GT_LINES)
    {
        char* text = gt_line_text(gt_count);

        text[0] = '\0';
        *gt_line_rgb(gt_count) = 0;
        gt_count++;
    }
    else
    {
        /* Ring buffer: overwrite the oldest line, then rotate the start. */
        gt_text[gt_start][0] = '\0';
        gt_rgb[gt_start] = 0;
        gt_start++;
        if (gt_start >= GT_LINES)
            gt_start = 0;
    }

    gt_col = 0;
}

static int gt_byte_offset_for_cell(const char* s, int cell)
{
    const char* cur = s;
    uint32_t cp = 0;
    int n = 0;

    while (n < cell && utf8_next(&cur, &cp))
        n++;

    return (int)(cur - s);
}

static void gt_copy_cells(const char* src, char* dst, int max_cells)
{
    const char* cur = src;
    int out = 0;
    int n = 0;

    while (n < max_cells && *cur != '\0')
    {
        const char* start = cur;
        uint32_t cp = 0;

        if (!utf8_next(&cur, &cp))
            break;

        int len = (int)(cur - start);
        if (out + len >= GT_TEXT_BYTES)
            break;

        for (int i = 0; i < len; i++)
            dst[out++] = start[i];
        n++;
    }

    dst[out] = '\0';
}

static int gt_encode_utf8(uint32_t cp, char* out)
{
    if (cp < 0x80u)
    {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u)
    {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp < 0x10000u)
    {
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    if (cp < 0x110000u)
    {
        out[0] = (char)(0xF0u | (cp >> 18));
        out[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4;
    }

    out[0] = '?';
    return 1;
}

void gui_term_putc(uint32_t c)
{
    int line;
    unsigned long long now;

    gt_init();
    gt_dirty = 1;

    now = timer_ms();
    if (now - gt_last_char >= GT_IDLE_MS)
        gt_last_render = 0;
    gt_last_char = now;

    if (c == '\n')
    {
        gt_newline();
        gui_term_tick();
        return;
    }
    if (c == '\r')
    {
        gt_col = 0;
        gui_term_tick();
        return;
    }
    if (c == '\b')
    {
        if (gt_col > 0)
        {
            char* text;

            line = gt_count - 1;
            text = gt_line_text(line);
            int off = gt_byte_offset_for_cell(text, gt_col - 1);
            text[off] = '\0';
            gt_col--;
        }
        gui_term_tick();
        return;
    }
    if (c == '\t')
    {
        do
            gui_term_putc(' ');
        while ((gt_col & 3) != 0);
        return;
    }
    if (c < 32 || c == 127)
        return;

    if (gt_col >= GT_COLS)
        gt_newline();

    line = gt_count - 1;
    char* text = gt_line_text(line);
    int off = gt_byte_offset_for_cell(text, gt_col);
    char encoded[4];
    int len = gt_encode_utf8(c, encoded);

    if (off + len >= GT_TEXT_BYTES)
    {
        gt_newline();
        line = gt_count - 1;
        text = gt_line_text(line);
        off = 0;
    }

    for (int i = 0; i < len; i++)
        text[off + i] = encoded[i];
    text[off + len] = '\0';
    gt_col++;

    if (c != ' ' && *gt_line_rgb(line) == 0)
        *gt_line_rgb(line) = gt_palette[text_color & 0x0F];

    gui_term_tick();
}

void gui_term_clear(void)
{
    gt_init();
    gt_reset();
}

/* Keys that console commands ask for while captured: let "press a key" and
   pagers continue a little, then act as if the user pressed Esc. */
int gui_term_fake_key(void)
{
    gt_key_calls++;
    return gt_key_calls < 64 ? ' ' : 255;
}

static void gt_puts(const char* s)
{
    const char* cursor = s;
    uint32_t cp = 0;

    while (utf8_next(&cursor, &cp))
        gui_term_putc(cp);
}

void gui_term_set_view(int x, int y, int w, int h, int scroll)
{
    gt_view_x = x;
    gt_view_y = y;
    gt_view_w = w;
    gt_view_h = h;
    gt_view_scroll = scroll;
    gt_view_valid = 1;
}

static void gui_term_render(void)
{
    int px;
    int py;
    int pw;
    int ph;
    int rows;
    int cols;
    int n;
    int first;
    int i;

    if (!gt_view_valid || !gui_term_interactive || !fb_is_available())
        return;

    px = gt_view_x + 14;
    py = gt_view_y + 42;
    pw = gt_view_w - 28;
    ph = gt_view_h - 104;
    rows = (gt_view_h - 120) / 14;
    cols = (gt_view_w - 68) / 8;
    if (rows < 1) rows = 1;
    if (cols < 1) cols = 1;

    fb_draw_rgrad(px, py, pw, ph, 6, 0x00123049, 0x00061622);
    n = gt_count;
    first = n - rows - gt_view_scroll;
    if (first < 0) first = 0;

    for (i = 0; i < rows; ++i)
    {
        int line = first + i;
        unsigned int color;

        if (line >= n) break;
        if (cols > GT_COLS) cols = GT_COLS;
        gt_copy_cells(gt_line_text(line), gt_tmp, cols);
        color = *gt_line_rgb(line) ? *gt_line_rgb(line) : 0x00EAF6FF;
        fb_draw_text(px + 12, py + 8 + i * 14, gt_tmp, color);
    }

    fb_draw_rgrad(px + pw - 16, py + 6, 10, ph - 12, 4,
                  0x00071826, 0x00071826);
    if (n > rows)
    {
        int mxs = n - rows;
        int tl = ph - 12;
        int th = tl * rows / n;
        int tp;
        if (th < 24) th = 24;
        if (th > tl) th = tl;
        if (gt_view_scroll > mxs) gt_view_scroll = mxs;
        tp = (tl - th) * (mxs - gt_view_scroll) / mxs;
        fb_draw_rgrad(px + pw - 16, py + 6 + tp, 10, th, 4,
                      0x008FDBFF, 0x002BA3E6);
    }

    fb_draw_rgrad(px - 1, gt_view_y + gt_view_h - 53, pw + 2, 34, 7,
                  0x002F6C94, 0x002F6C94);
    fb_draw_rgrad(px, gt_view_y + gt_view_h - 52, pw, 32, 6,
                  0x00123049, 0x00061622);
    fb_draw_text(px + 12, gt_view_y + gt_view_h - 42,
                 ui_str(UI_GTERM_RUNNING), 0x008FDBFF);
    fb_draw_text(px + 92, gt_view_y + gt_view_h - 42,
                 ui_str(UI_GTERM_STOP_HINT), 0x00EAF6FF);
    fb_draw_text(px + 12, gt_view_y + gt_view_h - 26,
                 ui_str(UI_GTERM_OUTPUT_HINT), 0x008FB8D0);

    fb_present();
    fb_draw_cursor(mouse_x(), mouse_y());
}

void gui_term_tick(void)
{
    unsigned long long now;

    if (!gui_term_interactive || !gt_dirty)
        return;

    now = timer_ms();
    if (gt_last_render != 0 && now - gt_last_render < GT_RENDER_MS)
        return;

    gt_last_render = now;
    gt_dirty = 0;
    gui_term_render();
}

void gui_term_flush(void)
{
    if (!gui_term_interactive || !gt_dirty)
        return;

    gt_dirty = 0;
    gt_last_render = timer_ms();
    gui_term_render();
}

static const char* gt_base_name(const char* path)
{
    const char* base = path;
    if (!path) return "";
    while (*path)
    {
        if (*path == '/' || *path == '\\')
            base = path + 1;
        path++;
    }
    return base;
}

static int gt_run_console_file(const char* filename)
{
    unsigned char saved = text_color;
    int result;
    int cancelled;

    if (strcmp(gt_base_name(filename), "gui.nwo") == 0)
    {
        gt_refuse(ui_str(UI_GTERM_BUSY));
        return 0;
    }

    if (gt_col > 0)
        gui_term_putc('\n');
    text_color = TERM_COLOR_LIGHT_CYAN;
    gt_puts("user@nwos$ run ");
    gt_puts(filename);
    gui_term_putc('\n');
    text_color = saved;

    gui_term_interactive = 1;
    gui_term_capture = 1;
    gt_last_render = 0;
    nwo_vm_cancel_begin();

    result = nwo_run_console(filename);
    cancelled = nwo_vm_cancelled();

    nwo_vm_cancel_end();
    gui_term_interactive = 0;
    gui_term_capture = 0;
    text_color = saved;

    if (cancelled)
        gt_puts(ui_str(UI_GTERM_STOPPED));
    else if (result < 0)
        gt_refuse("\nProgram failed.\n");
    else
        gt_puts(ui_str(UI_GTERM_STARTED));

    gt_dirty = 1;
    gt_last_render = 0;
    gui_term_render();
    return 0;
}

void gui_term_pending_run(const char* filename)
{
    int i = 0;
    if (!filename) filename = "";
    while (filename[i] != '\0' && i < GT_IN)
    {
        gt_pending[i] = filename[i];
        i++;
    }
    gt_pending[i] = '\0';
    gt_pending_valid = 1;
}

static int gt_word_is(const char* cmd, const char* word)
{
    int n = 0;

    while (word[n] != '\0')
    {
        if (cmd[n] != word[n])
            return 0;
        n++;
    }
    return cmd[n] == '\0' || cmd[n] == ' ';
}

static void gt_refuse(const char* why)
{
    unsigned char saved = text_color;

    text_color = TERM_COLOR_LIGHT_RED;
    gt_puts(why);
    gui_term_putc('\n');
    text_color = saved;
}

static int gt_run(void)
{
    char cmd[GT_IN + 1];
    int n = 0;
    int start = 0;
    int ret = 0;
    unsigned char saved = text_color;

    gt_init();

    while (start < gt_in_len && gt_in[start] == ' ')
        start++;
    for (int i = start; i < gt_in_len && n < GT_IN; i++)
        cmd[n++] = gt_in[i];
    while (n > 0 && cmd[n - 1] == ' ')
        n--;
    cmd[n] = '\0';

    gt_in[0] = '\0';
    gt_in_len = 0;
    gt_in_pos = 0;

    if (n == 0)
        return 0;

    /* history */
    if (gt_hist_n == 0 || strcmp(gt_hist[gt_hist_n - 1], cmd) != 0)
    {
        if (gt_hist_n >= GT_HIST)
        {
            for (int i = 1; i < GT_HIST; i++)
                strcpy(gt_hist[i - 1], gt_hist[i]);
            gt_hist_n = GT_HIST - 1;
        }
        strcpy(gt_hist[gt_hist_n++], cmd);
    }
    gt_hist_pos = gt_hist_n;

    if (gt_col > 0)
        gui_term_putc('\n');
    text_color = TERM_COLOR_LIGHT_CYAN;
    gt_puts("user@nwos$ ");
    gt_puts(cmd);
    gui_term_putc('\n');
    text_color = saved;

    if (gt_word_is(cmd, "exit"))
        return 14;
    if (gt_word_is(cmd, "clear") || gt_word_is(cmd, "cls"))
    {
        gt_reset();
        return 0;
    }
    if (gt_word_is(cmd, "calc"))
        return 10;
    if (gt_word_is(cmd, "files"))
        return 12;
    if (gt_word_is(cmd, "settings") || gt_word_is(cmd, "control"))
        return 13;
    if (gt_word_is(cmd, "monitor") || gt_word_is(cmd, "taskmgr"))
        return 15;
    if (gt_word_is(cmd, "editor") || gt_word_is(cmd, "edit"))
    {
        const char* p = cmd;
        int k = 0;

        while (*p && *p != ' ')
            p++;
        while (*p == ' ')
            p++;
        while (*p && k < 63)
            gt_edit_name[k++] = *p++;
        gt_edit_name[k] = '\0';
        if (k == 0)
            strcpy(gt_edit_name, "note.txt");
        return 11;
    }
    if (gt_word_is(cmd, "run"))
    {
        const char* p = cmd + 3;
        const char* base;
        const char* q;

        while (*p == ' ')
            p++;
        if (*p == '\0')
        {
            gt_puts(ui_str(UI_GTERM_USAGE));
            text_color = saved;
            return 0;
        }
        base = p;
        q = p;
        while (*q)
        {
            if (*q == '/' || *q == '\\')
                base = q + 1;
            q++;
        }
        if (strcmp(base, "gui.nwo") == 0)
        {
            gt_puts(ui_str(UI_GTERM_BUSY));
            text_color = saved;
            return 0;
        }

        text_color = saved;
        if (nwo_program_is_gui(p))
        {
            nwo_default_window(p, p);
            return 0;
        }
        return gt_run_console_file(p);
    }

    if (strcmp(cmd, "rm -rf /") == 0 || strcmp(cmd, "rm /") == 0 ||
        strcmp(cmd, "rm disk/") == 0)
    {
        gt_refuse(ui_str(UI_GTERM_REFUSED));
        return 0;
    }

    gt_key_calls = 0;
    gui_term_capture = 1;
    gui_term_interactive = 1;   /* console commands may read keys */
    shell_execute(cmd);
    gui_term_interactive = 0;
    gui_term_capture = 0;
    text_color = saved;

    if (gt_col > 0)
        gui_term_putc('\n');
    return 0;
}

static void gt_load_hist(void)
{
    int i = 0;

    while (gt_hist[gt_hist_pos][i] != '\0' && i < GT_IN)
    {
        gt_in[i] = gt_hist[gt_hist_pos][i];
        i++;
    }
    gt_in[i] = '\0';
    gt_in_len = i;
    gt_in_pos = i;
}

int gui_term_shi(int op, int a)
{
    gt_init();

    switch (op)
    {
        case 0: return gt_col > 0 ? gt_count : gt_count - 1;
        case 1:
            if (a < 0 || a >= gt_count) return 0x00EAF6FF;
            return (int)(*gt_line_rgb(a) ? *gt_line_rgb(a) : 0x00EAF6FF);
        case 2: gt_reset(); return 0;
        case 3: return gt_in_len;
        case 4:
            if (a >= 32 && a <= 126 && gt_in_len < GT_IN - 1)
            {
                for (int i = gt_in_len; i > gt_in_pos; --i)
                    gt_in[i] = gt_in[i - 1];
                gt_in[gt_in_pos] = (char)a;
                gt_in_len++;
                gt_in_pos++;
                gt_in[gt_in_len] = '\0';
            }
            return gt_in_len;
        case 5:
            if (gt_in_pos > 0)
            {
                for (int i = gt_in_pos - 1; i < gt_in_len - 1; ++i)
                    gt_in[i] = gt_in[i + 1];
                gt_in_len--;
                gt_in_pos--;
                gt_in[gt_in_len] = '\0';
            }
            return gt_in_len;
        case 6: return gt_run();
        case 7:
            if (gt_hist_n > 0)
            {
                if (gt_hist_pos > 0)
                    gt_hist_pos--;
                gt_load_hist();
            }
            return gt_in_len;
        case 8:
            if (gt_hist_pos < gt_hist_n - 1)
            {
                gt_hist_pos++;
                gt_load_hist();
            }
            else
            {
                gt_hist_pos = gt_hist_n;
                gt_in[0] = '\0';
                gt_in_len = 0;
                gt_in_pos = 0;
            }
            return gt_in_len;
        case 9: gt_in[0] = '\0'; gt_in_len = 0; gt_in_pos = 0; return 0;
        case 14:
            if (gt_in_pos > 0) gt_in_pos--;
            return gt_in_pos;
        case 15:
            if (gt_in_pos < gt_in_len) gt_in_pos++;
            return gt_in_pos;
        case 16:
            if (gt_in_pos < gt_in_len)
            {
                for (int i = gt_in_pos; i < gt_in_len - 1; ++i)
                    gt_in[i] = gt_in[i + 1];
                gt_in_len--;
                gt_in[gt_in_len] = '\0';
            }
            return gt_in_len;
        case 17: gt_in_pos = 0; return 0;
        case 18: gt_in_pos = gt_in_len; return gt_in_len;
        case 19: return gt_in_pos;
        case 10:
            if (a < 0 || a >= gt_count) return 0;
            { int n = 0; const char* text = gt_line_text(a); while (text[n]) n++; return n; }
        case 11:
            gt_reset();
            {
                unsigned char saved = text_color;
                text_color = TERM_COLOR_LIGHT_CYAN;
                gt_puts(ui_str(UI_GTERM_BANNER1));
                gt_puts(ui_str(UI_GTERM_BANNER2));
                gt_puts(ui_str(UI_GTERM_BANNER3));
                text_color = saved;
            }
            return 0;
        case 13:
            if (gt_pending_valid)
            {
                char pending[GT_IN + 1];
                int i = 0;
                while (gt_pending[i] != '\0' && i < GT_IN)
                {
                    pending[i] = gt_pending[i];
                    i++;
                }
                pending[i] = '\0';
                gt_pending_valid = 0;
                return gt_run_console_file(pending);
            }
            return 0;
        default: return 0;
    }
}

const char* gui_term_shs(int op, int a)
{
    gt_init();

    switch (op)
    {
        case 0:
            if (a < 0 || a >= gt_count) return "";
            return gt_line_text(a);
        case 1: return gt_in;
        case 2: return gt_edit_name;
        case 3: return fs_current_path();
        case 5:
        {
            /* line (a & 4095) cut to (a >> 12) columns */
            int idx = a & 4095;
            int cols = a >> 12;
            int k = 0;

            if (idx >= gt_count) return "";
            if (cols > GT_COLS) cols = GT_COLS;
            gt_copy_cells(gt_line_text(idx), gt_tmp, cols);
            return gt_tmp;
        }
        default: return "";
    }
}
