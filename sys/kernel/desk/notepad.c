/* NwOS Notepad: edit, open and save text files.  Drawn straight by the
 * desktop, so its state is shared (never swapped). */
#include "../nwos_internal.h"
#include "../fb.h"
#include "../../../drivers/keyboard.h"
#include "shell_apps.h"

int nwf_dialog_confirm(const char* message);

#define LIMIT   65536
#define LINE_H  12
#define ENTRIES 160

static char text[LIMIT];
static int  len, cursor, top, left, modified;
static char path[256];                  /* "" = never saved */
static char status[64];
static int  area_x, area_y, area_w, area_h;
static int  follow;                     /* scroll to the cursor once */

/* ---------- the Open / Save As panel ------------------------------------ */

static int  panel;                      /* 0 none, 1 open, 2 save as */
static char folder[200];
static char file[MAX_FILENAME];
static int  field;                      /* 0 folder, 1 name */
static int  list_top, entries, chosen = -1;
static struct { char name[MAX_FILENAME]; int dir; } entry[ENTRIES];

static const char* const formats[] =
    { ".txt", ".md", ".HC", ".nw", ".py", ".sh", ".cfg", ".html" };
#define FORMATS 8

static int length(const char* s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void copy(char* out, int cap, const char* s)
{
    int n = 0;
    while (s[n] && n + 1 < cap) { out[n] = s[n]; n++; }
    out[n] = '\0';
}

static void add(char* out, int cap, const char* s)
{
    int n = length(out);
    copy(out + n, cap - n, s);
}

static void add_number(char* out, int cap, int v)
{
    char t[12];
    int n = 11;
    t[n] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    add(out, cap, t + n);
}

static const char* leaf(const char* p)
{
    const char* l = p;
    for (; *p; p++)
        if (*p == '/') l = p + 1;
    return l;
}

static void join(char* out, int cap, const char* dir, const char* name)
{
    copy(out, cap, dir);
    int n = length(out);
    if (!n || out[n - 1] != '/') add(out, cap, "/");
    add(out, cap, name);
}

/* ---------- the text ----------------------------------------------------- */

static void clear_text(void)
{
    len = cursor = top = left = modified = 0;
    path[0] = status[0] = '\0';
}

static int discard(void)
{
    return !modified || nwf_dialog_confirm("Discard unsaved changes?");
}

static int load(const char* from)
{
    unsigned int size = 0;

    if (!fs_path_is_file(from)) return 0;
    if (fs_get_file_size_path(from) >= LIMIT)
    {
        copy(status, sizeof(status), "File is larger than 64 KB.");
        return 0;
    }
    clear_text();
    copy(path, sizeof(path), from);
    if (fs_read_binary_path(from, (unsigned char*)text, LIMIT - 1, &size))
        len = (int)size;
    return 1;
}

static int save(const char* to)
{
    fs_quiet = 1;
    int ok = fs_write_binary_path(to, (const unsigned char*)text,
                                  (unsigned int)len);
    fs_quiet = 0;
    if (ok)
    {
        copy(path, sizeof(path), to);
        modified = 0;
        copy(status, sizeof(status), "Saved.");
    }
    else
        copy(status, sizeof(status), "Cannot save here.");
    return ok;
}

void notepad_open(const char* from)
{
    status[0] = '\0';
    if (!from) return;
    panel = 0;
    if (strcmp(from, path) == 0 && modified) return;
    if (discard()) load(from);
}

const char* notepad_title(void)
{
    static char title[64];
    copy(title, sizeof(title), path[0] ? leaf(path) : "Untitled");
    if (modified) add(title, sizeof(title), " *");
    add(title, sizeof(title), " - Notepad");
    return title;
}

static void insert(char c)
{
    if (len >= LIMIT - 1) return;
    for (int i = len; i > cursor; i--) text[i] = text[i - 1];
    text[cursor++] = c;
    len++;
    modified = 1;
}

static void erase(int at)
{
    if (at < 0 || at >= len) return;
    for (int i = at; i + 1 < len; i++) text[i] = text[i + 1];
    len--;
    modified = 1;
}

static int row_start(int at)
{
    while (at > 0 && text[at - 1] != '\n') at--;
    return at;
}

static int row_end(int at)
{
    while (at < len && text[at] != '\n') at++;
    return at;
}

static int row_of(int at)
{
    int n = 0;
    for (int i = 0; i < at; i++)
        if (text[i] == '\n') n++;
    return n;
}

static int start_of_row(int n)
{
    int i = 0;
    while (n > 0 && i < len)
        if (text[i++] == '\n') n--;
    return i;
}

static void move_lines(int by)
{
    int column = cursor - row_start(cursor);
    while (by < 0 && row_start(cursor) > 0)
    {
        cursor = row_start(cursor) - 1;
        by++;
        cursor = row_start(cursor) + column < cursor
                     ? row_start(cursor) + column : cursor;
    }
    while (by > 0 && row_end(cursor) < len)
    {
        int next = row_end(cursor) + 1;
        cursor = next + column < row_end(next) ? next + column
                                                 : row_end(next);
        by--;
    }
}

/* ---------- panel -------------------------------------------------------- */

static void scan(void)
{
    int dir = fs_resolve_dir_path(folder);

    entries = list_top = 0;
    chosen = -1;
    if (dir < 0) return;
    copy(entry[0].name, MAX_FILENAME, "..");
    entry[0].dir = 1;
    entries = 1;
    for (int pass = 1; pass >= 0; pass--)       /* folders first */
        for (int i = 1; i < fs_dir_cap && entries < ENTRIES; i++)
        {
            if (!directory[i].used || directory[i].parent != dir ||
                fs_entry_hidden(i) ||
                (directory[i].type == FS_TYPE_DIR) != pass) continue;
            copy(entry[entries].name, MAX_FILENAME, directory[i].name);
            entry[entries++].dir = pass;
        }
}

static void open_panel(int which)
{
    status[0] = '\0';
    if (path[0])
    {
        int n = (int)(leaf(path) - path);
        copy(folder, sizeof(folder), path);
        folder[n > 1 ? n - 1 : 1] = '\0';
        copy(file, sizeof(file), which == 2 ? leaf(path) : "");
    }
    else
    {
        uint16_t saved = current_dir;
        fs_enter_user_home();
        copy(folder, sizeof(folder), fs_current_path());
        current_dir = saved;
        copy(file, sizeof(file), which == 2 ? "note.txt" : "");
    }
    panel = which;
    field = 1;
    scan();
}

static void go_to(const char* name)
{
    if (strcmp(name, "..") == 0)
    {
        int n = (int)(leaf(folder) - folder);
        folder[n > 1 ? n - 1 : 1] = '\0';
    }
    else
    {
        char next[200];
        join(next, sizeof(next), folder, name);
        copy(folder, sizeof(folder), next);
    }
    scan();
}

static void accept(void)
{
    char full[256];

    if (fs_resolve_dir_path(folder) < 0)
    {
        copy(status, sizeof(status), "No such folder.");
        return;
    }
    if (!file[0]) { scan(); return; }
    join(full, sizeof(full), folder, file);
    if (panel == 1)
    {
        if (!fs_path_is_file(full))
        {
            copy(status, sizeof(status), "No such file.");
            return;
        }
        if (discard() && load(full)) panel = 0;
        return;
    }
    if (strcmp(full, path) != 0 && fs_path_is_file(full) &&
        !nwf_dialog_confirm("Replace the existing file?"))
        return;
    if (save(full)) panel = 0;
}

static void set_format(const char* extension)
{
    char base[MAX_FILENAME];
    int dot = -1;

    copy(base, sizeof(base), file[0] ? file : "note");
    for (int i = 1; base[i]; i++)
        if (base[i] == '.') dot = i;
    if (dot > 0) base[dot] = '\0';
    base[MAX_FILENAME - 1 - length(extension)] = '\0';
    copy(file, sizeof(file), base);
    add(file, sizeof(file), extension);
}

/* ---------- drawing ------------------------------------------------------ */

static void raised(int x, int y, int w, int h)
{
    fb_draw_rect(x, y, w, h, 0x00000000);
    fb_draw_rect(x, y, w - 1, h - 1, 0x00FFFFFF);
    fb_draw_rect(x + 1, y + 1, w - 2, h - 2, 0x00808080);
    fb_draw_rect(x + 1, y + 1, w - 3, h - 3, 0x00DFDFDF);
    fb_draw_rect(x + 2, y + 2, w - 4, h - 4, 0x00C0C0C0);
}

static void sunken(int x, int y, int w, int h)
{
    fb_draw_rect(x, y, w, h, 0x00FFFFFF);
    fb_draw_rect(x, y, w - 1, h - 1, 0x00808080);
    fb_draw_rect(x + 1, y + 1, w - 2, h - 2, 0x00000000);
    fb_draw_rect(x + 2, y + 2, w - 4, h - 4, 0x00FFFFFF);
}

static void button(int x, int y, int w, const char* label)
{
    raised(x, y, w, 22);
    fb_draw_text(x + (w - length(label) * 8) / 2, y + 7, label, 0x00000000);
}

static int hit(int mx, int my, int x, int y, int w, int h)
{
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

/* at most `room` characters, showing the end if `tail` */
static void clipped(int x, int y, const char* s, int room, int tail,
                    uint32_t color)
{
    char out[180];
    int n = length(s);

    if (room > (int)sizeof(out) - 1) room = sizeof(out) - 1;
    if (room <= 0) return;
    if (tail && n > room) s += n - room;
    copy(out, room + 1, s);
    fb_draw_text(x, y, out, color);
}

static void draw_panel(void)
{
    int x = area_x + 8, y = area_y + 34, w = area_w - 16;
    int rows = (area_h - 34 - 166) / 18;

    fb_draw_text(x + 4, y + 8, panel == 1 ? "Open a file" : "Save as", 0);
    fb_draw_text(x + 4, y + 34, "Folder:", 0);
    sunken(x + 68, y + 26, w - 68, 24);
    clipped(x + 76, y + 34, folder, (w - 96) / 8, 1, 0);
    if (field == 0)
    {
        int n = length(folder), room = (w - 96) / 8;
        fb_draw_rect(x + 76 + (n < room ? n : room) * 8, y + 32, 2, 12, 0);
    }
    sunken(x, y + 56, w, rows * 18 + 6);
    for (int i = 0; i < rows && list_top + i < entries; i++)
    {
        int at = list_top + i, ey = y + 59 + i * 18;
        uint32_t color = 0;
        if (at == chosen)
        {
            fb_draw_rect(x + 3, ey, w - 6, 18, 0x00000080);
            color = 0x00FFFFFF;
        }
        if (entry[at].dir)
        {
            fb_draw_rect(x + 9, ey + 4, 6, 2, 0x00808000);
            fb_draw_rect(x + 9, ey + 6, 14, 9, 0x00E8D070);
        }
        clipped(x + 30, ey + 5, entry[at].name, (w - 40) / 8, 0, color);
    }
    int by = y + 56 + rows * 18 + 14;
    fb_draw_text(x + 4, by + 8, "Name:", 0);
    sunken(x + 68, by, w - 68, 24);
    clipped(x + 76, by + 8, file, (w - 96) / 8, 1, 0);
    if (field == 1)
        fb_draw_rect(x + 76 + length(file) * 8, by + 6, 2, 12, 0);
    if (panel == 2)
    {
        fb_draw_text(x + 4, by + 39, "Format:", 0);
        for (int i = 0; i < FORMATS; i++)
            button(x + 68 + i * 52, by + 32, 50, formats[i]);
    }
    button(x + w - 184, by + 62, 88, panel == 1 ? "Open" : "Save");
    button(x + w - 88, by + 62, 88, "Cancel");
    fb_draw_text(x + 4, by + 69, status, 0x00800000);
}

static void draw_text_area(void)
{
    int x = area_x + 6, y = area_y + 30;
    int w = area_w - 12, h = area_h - 30 - 24;
    int rows = (h - 8) / LINE_H, columns = (w - 20) / 8;
    int line = row_of(cursor), column = cursor - row_start(cursor);
    int lines = row_of(len) + 1;

    if (follow)
    {
        if (line < top) top = line;
        if (line >= top + rows) top = line - rows + 1;
        if (column < left) left = column;
        if (column >= left + columns) left = column - columns + 1;
        follow = 0;
    }
    if (top > lines - 1) top = lines - 1;
    if (top < 0) top = 0;

    sunken(x, y, w, h);
    int at = start_of_row(top);
    for (int row = 0; row < rows && at <= len; row++)
    {
        int end = row_end(at);
        for (int i = at + left, c = 0; i < end && c < columns; i++, c++)
        {
            char glyph[2] = { text[i] == '\t' ? ' ' : text[i], 0 };
            if ((unsigned char)glyph[0] < 32) glyph[0] = '.';
            fb_draw_text(x + 6 + c * 8, y + 6 + row * LINE_H, glyph, 0);
        }
        if (top + row == line && column >= left && column - left <= columns)
            fb_draw_rect(x + 6 + (column - left) * 8, y + 4 + row * LINE_H,
                         2, 12, 0x00000000);
        at = end + 1;
    }
    /* position in the file */
    fb_draw_rect(x + w - 10, y + 2, 8, h - 4, 0x00DFDFDF);
    if (lines > rows)
    {
        int size = (h - 4) * rows / lines;
        if (size < 16) size = 16;
        raised(x + w - 10,
               y + 2 + (h - 4 - size) * top / (lines - 1), 8, size);
    }
    else
        raised(x + w - 10, y + 2, 8, h - 4);

    char info[80] = "Ln ";
    add_number(info, sizeof(info), line + 1);
    add(info, sizeof(info), ", Col ");
    add_number(info, sizeof(info), column + 1);
    fb_draw_text(area_x + area_w - 130, area_y + area_h - 16, info, 0);
    clipped(area_x + 10, area_y + area_h - 16,
            status[0] ? status : path[0] ? path : "Not saved yet",
            (area_w - 160) / 8, !status[0], 0);
}

void notepad_draw(int x, int y, int w, int h)
{
    area_x = x; area_y = y; area_w = w; area_h = h;
    fb_draw_rect(x, y, w, h, 0x00C0C0C0);
    button(x + 6, y + 4, 56, "New");
    button(x + 66, y + 4, 56, "Open");
    button(x + 126, y + 4, 56, "Save");
    button(x + 186, y + 4, 80, "Save As");
    if (panel) draw_panel();
    else draw_text_area();
}

/* ---------- input -------------------------------------------------------- */

void notepad_click(int mx, int my)
{
    int x = area_x, y = area_y;

    if (hit(mx, my, x + 6, y + 4, 56, 22))
    {
        if (discard()) { clear_text(); panel = 0; }
        return;
    }
    if (hit(mx, my, x + 66, y + 4, 56, 22)) { open_panel(1); return; }
    if (hit(mx, my, x + 126, y + 4, 56, 22)) { notepad_key(19); return; }
    if (hit(mx, my, x + 186, y + 4, 80, 22)) { open_panel(2); return; }

    if (!panel)
    {
        int rows = (area_h - 30 - 24 - 8) / LINE_H;
        if (hit(mx, my, x + area_w - 20, y + 30, 14, area_h - 54))
        {
            top += my < y + area_h / 2 ? 1 - rows : rows - 1;
            if (top < 0) top = 0;
            return;
        }
        int row = (my - (y + 36)) / LINE_H;
        int column = (mx - (x + 12) + 4) / 8;
        if (my < y + 30 || my >= y + area_h - 24 || row < 0) return;
        int line = top + row, last = row_of(len);
        int at = start_of_row(line > last ? last : line);
        int want = at + left + (column > 0 ? column : 0);
        cursor = want < row_end(at) ? want : row_end(at);
        follow = 1;
        status[0] = '\0';
        return;
    }

    int px = x + 8, py = y + 34, w = area_w - 16;
    int rows = (area_h - 34 - 166) / 18;
    int by = py + 56 + rows * 18 + 14;

    if (hit(mx, my, px + 68, py + 26, w - 68, 24)) field = 0;
    if (hit(mx, my, px + 68, by, w - 68, 24)) field = 1;
    if (hit(mx, my, px, py + 59, w, rows * 18))
    {
        int at = list_top + (my - py - 59) / 18;
        if (at >= entries) return;
        status[0] = '\0';
        if (entry[at].dir) go_to(entry[at].name);
        else if (chosen == at) accept();        /* second click */
        else
        {
            chosen = at;
            copy(file, sizeof(file), entry[at].name);
            field = 1;
        }
        return;
    }
    if (panel == 2)
        for (int i = 0; i < FORMATS; i++)
            if (hit(mx, my, px + 68 + i * 52, by + 32, 50, 22))
                set_format(formats[i]);
    if (hit(mx, my, px + w - 184, by + 62, 88, 22)) accept();
    else if (hit(mx, my, px + w - 88, by + 62, 88, 22)) panel = 0;
}

void notepad_key(int key)
{
    status[0] = '\0';
    if (panel)
    {
        char* into = field ? file : folder;
        int cap = field ? (int)sizeof(file) : (int)sizeof(folder);
        int n = length(into);

        if (key == KEY_ESC) panel = 0;
        else if (key == KEY_TAB) field = !field;
        else if (key == KEY_ENTER)
        {
            if (field == 0) { scan(); field = 1; }
            else accept();
        }
        else if (key == KEY_BACKSPACE) { if (n) into[n - 1] = '\0'; }
        else if (key >= 32 && key <= 126 && n + 1 < cap &&
                 !(field && (key == ' ' || key == '/')))
        {
            into[n] = (char)key;
            into[n + 1] = '\0';
        }
        return;
    }

    follow = 1;
    if (key == 19)                              /* Ctrl+S */
    {
        if (path[0]) save(path);
        else open_panel(2);
    }
    else if (key == 15) open_panel(1);          /* Ctrl+O */
    else if (key == KEY_ENTER) insert('\n');
    else if (key == KEY_TAB)
        for (int i = 0; i < 4; i++) insert(' ');
    else if (key == KEY_BACKSPACE)
    {
        if (cursor > 0) erase(--cursor);
    }
    else if (key == KEY_DELETE) erase(cursor);
    else if (key == KEY_LEFT) { if (cursor > 0) cursor--; }
    else if (key == KEY_RIGHT) { if (cursor < len) cursor++; }
    else if (key == KEY_UP) move_lines(-1);
    else if (key == KEY_DOWN) move_lines(1);
    else if (key == KEY_HOME) cursor = row_start(cursor);
    else if (key == KEY_END) cursor = row_end(cursor);
    else if (key >= 32 && key <= 126) insert((char)key);
}

void notepad_wheel(int notches)
{
    if (panel)
    {
        list_top -= notches * 3;
        if (list_top > entries - 1) list_top = entries - 1;
        if (list_top < 0) list_top = 0;
        return;
    }
    top -= notches * 3;
    if (top < 0) top = 0;
}
