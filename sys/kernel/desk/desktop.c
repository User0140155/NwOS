/* Desktop icons: the built in programs plus everything in ~/Desktop.
 * Shared state, never swapped (see desk.c). */
#include "../nwos_internal.h"
#include "desk.h"
#include "shell_apps.h"

int  nwf_fs_delete(const char* name);
int  nwf_fs_rename(const char* old_name, const char* new_name);
const char* nwf_dialog_input(const char* prompt, const char* initial);
int  nwf_dialog_confirm(const char* message);

#define ICONS    48
#define TEXT_MAX 6144
#define BUILTINS 7
#define CELL_W   88
#define CELL_H   68
#define ROWS     10
#define COLS     14

enum { K_PROMPT, K_FOLDER, K_NOTEPAD, K_CALC, K_SETTINGS, K_MONITOR, K_GAME,
       K_PROGRAM, K_COMPUTER, K_ENGINE, K_PAINT, K_OFF, K_MEDIA, K_PHOTO };

static const struct { const char* name; int kind; } builtin[BUILTINS] = {
    { "Computer", K_COMPUTER }, { "Prompt", K_PROMPT },
    { "Notepad", K_NOTEPAD },   { "Calc", K_CALC },
    { "Settings", K_SETTINGS }, { "Tasks", K_MONITOR },
    { "NwEngine", K_ENGINE },
};

static struct
{
    char name[MAX_FILENAME];
    int kind, x, y, dir;
} icon[ICONS];
static int icons;
static char folder[160];                    /* ~/Desktop */

static struct { char name[MAX_FILENAME]; int x, y; } place[ICONS];
static int places, loaded;

/* The taskbar is per-user. Built-in kinds are stable across boots; custom
   entries retain the command and title of the program that was pinned. */
#define TASKBAR_MAX 12
enum { TB_EXPLORER = 1, TB_PROMPT, TB_TASKMGR, TB_SETTINGS,
       TB_NOTEPAD, TB_CALCULATOR, TB_CUSTOM = 8 };
typedef struct {
    int kind;
    char title[40];
    char cwd[128];
    char command[160];
} taskbar_entry;
static taskbar_entry taskbar[TASKBAR_MAX];
static int taskbar_count, taskbar_loaded;
static char taskbar_path[180];

static void copy(char* out, int cap, const char* s)
{
    int n = 0;
    while (s[n] && n + 1 < cap) { out[n] = s[n]; n++; }
    out[n] = '\0';
}

static void add(char* out, int cap, const char* s)
{
    int n = 0;
    while (out[n]) n++;
    copy(out + n, cap - n, s);
}

static int has_ext(const char* s, const char* ext)
{
    int n = 0, e = 0;
    while (s[n]) n++;
    while (ext[e]) e++;
    if (n <= e) return 0;
    for (int i = 0; i < e; i++)
    {
        char c = s[n - e + i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != ext[i]) return 0;
    }
    return 1;
}

static int is_picture(const char* s)
{
    return has_ext(s, ".png") || has_ext(s, ".jpg") || has_ext(s, ".jpeg");
}

static void home_path(char* out, int cap, const char* leaf)
{
    uint16_t saved = current_dir;
    fs_enter_user_home();
    copy(out, cap, fs_current_path());
    current_dir = saved;
    add(out, cap, out[0] && out[1] ? "/" : "");
    add(out, cap, leaf);
}

/* ---------- taskbar pins ------------------------------------------------- */

static int number(const char** p);
static void put_number(char* out, int cap, int v);

static void taskbar_load(void)
{
    static unsigned char text[TEXT_MAX];
    char path[180];
    unsigned int size = 0;

    home_path(path, sizeof(path), ".taskbar");
    if (taskbar_loaded && strcmp(taskbar_path, path) == 0) return;
    taskbar_loaded = 1;
    copy(taskbar_path, sizeof(taskbar_path), path);
    taskbar_count = 4;
    taskbar[0].kind = TB_EXPLORER; copy(taskbar[0].title, sizeof(taskbar[0].title), "Explorer");
    taskbar[1].kind = TB_PROMPT; copy(taskbar[1].title, sizeof(taskbar[1].title), "Prompt");
    taskbar[2].kind = TB_TASKMGR; copy(taskbar[2].title, sizeof(taskbar[2].title), "Task Manager");
    taskbar[3].kind = TB_SETTINGS; copy(taskbar[3].title, sizeof(taskbar[3].title), "Settings");
    for (int i = 0; i < TASKBAR_MAX; i++)
    {
        taskbar[i].cwd[0] = '\0';
        taskbar[i].command[0] = '\0';
    }

    if (!fs_path_is_file(path) ||
        !fs_read_binary_path(path, text, sizeof(text) - 1, &size))
        return;

    text[size < sizeof(text) ? size : sizeof(text) - 1] = '\0';
    taskbar_count = 0;
    const char* p = (const char*)text;
    while (*p && taskbar_count < TASKBAR_MAX)
    {
        taskbar_entry* e = &taskbar[taskbar_count];
        e->kind = number(&p);
        if (*p == '|') p++;
        int n = 0;
        while (*p && *p != '|' && *p != '\n')
        {
            if (n + 1 < (int)sizeof(e->title)) e->title[n++] = *p;
            p++;
        }
        e->title[n] = '\0';
        if (*p == '|') p++;
        n = 0;
        while (*p && *p != '|' && *p != '\n')
        {
            if (n + 1 < (int)sizeof(e->cwd)) e->cwd[n++] = *p;
            p++;
        }
        e->cwd[n] = '\0';
        if (*p == '|') p++;
        n = 0;
        while (*p && *p != '\n')
        {
            if (n + 1 < (int)sizeof(e->command)) e->command[n++] = *p;
            p++;
        }
        e->command[n] = '\0';
        if (*p == '\n') p++;
        if (e->kind >= TB_EXPLORER && e->kind <= TB_CUSTOM && e->title[0])
            taskbar_count++;
    }
}

static void taskbar_save(void)
{
    static char text[TEXT_MAX];
    char path[180];
    int used = 0;
    text[0] = '\0';
    for (int i = 0; i < taskbar_count; i++)
    {
        put_number(text, sizeof(text), taskbar[i].kind);
        add(text, sizeof(text), "|");
        add(text, sizeof(text), taskbar[i].title);
        add(text, sizeof(text), "|");
        add(text, sizeof(text), taskbar[i].cwd);
        add(text, sizeof(text), "|");
        add(text, sizeof(text), taskbar[i].command);
        add(text, sizeof(text), "\n");
    }
    while (text[used]) used++;
    home_path(path, sizeof(path), ".taskbar");
    fs_quiet = 1;
    fs_write_binary_path(path, (const unsigned char*)text, (unsigned int)used);
    fs_quiet = 0;
}

int desktop_taskbar_count(void)
{
    taskbar_load();
    return taskbar_count;
}

int desktop_taskbar_kind(int index)
{
    taskbar_load();
    return index >= 0 && index < taskbar_count ? taskbar[index].kind : 0;
}

const char* desktop_taskbar_title(int index)
{
    taskbar_load();
    return index >= 0 && index < taskbar_count ? taskbar[index].title : "";
}

const char* desktop_taskbar_command(int index)
{
    taskbar_load();
    return index >= 0 && index < taskbar_count ? taskbar[index].command : "";
}

const char* desktop_taskbar_cwd(int index)
{
    taskbar_load();
    return index >= 0 && index < taskbar_count ? taskbar[index].cwd : "";
}

void desktop_taskbar_move(int from, int to)
{
    taskbar_load();
    if (from < 0 || to < 0 || from >= taskbar_count || to >= taskbar_count ||
        from == to) return;
    taskbar_entry moving = taskbar[from];
    if (from < to)
        for (int i = from; i < to; i++) taskbar[i] = taskbar[i + 1];
    else
        for (int i = from; i > to; i--) taskbar[i] = taskbar[i - 1];
    taskbar[to] = moving;
    taskbar_save();
}

void desktop_taskbar_remove(int index)
{
    taskbar_load();
    if (index < 0 || index >= taskbar_count) return;
    for (int i = index; i + 1 < taskbar_count; i++)
        taskbar[i] = taskbar[i + 1];
    taskbar_count--;
    taskbar_save();
}

/* kind < TB_CUSTOM is a stable built-in; custom items are identified by the
   exact command and title rather than by a volatile task slot number. */
int desktop_taskbar_toggle(int kind, const char* title, const char* command,
                           const char* cwd)
{
    taskbar_load();
    if (kind < TB_EXPLORER || kind > TB_CUSTOM) return 0;
    for (int i = 0; i < taskbar_count; i++)
    {
        int same = taskbar[i].kind == kind;
        if (kind == TB_CUSTOM)
            same = same && strcmp(taskbar[i].title, title ? title : "") == 0 &&
                   strcmp(taskbar[i].command, command ? command : "") == 0 &&
                   strcmp(taskbar[i].cwd, cwd ? cwd : "") == 0;
        if (same) { desktop_taskbar_remove(i); return 0; }
    }
    if (taskbar_count >= TASKBAR_MAX) return 0;
    taskbar[taskbar_count].kind = kind;
    copy(taskbar[taskbar_count].title, sizeof(taskbar[taskbar_count].title),
         title && title[0] ? title : "Application");
    copy(taskbar[taskbar_count].cwd, sizeof(taskbar[taskbar_count].cwd),
         cwd ? cwd : "");
    copy(taskbar[taskbar_count].command, sizeof(taskbar[taskbar_count].command),
         command ? command : "");
    taskbar_count++;
    taskbar_save();
    return 1;
}

int desktop_taskbar_has(int kind, const char* title, const char* command,
                        const char* cwd)
{
    taskbar_load();
    for (int i = 0; i < taskbar_count; i++)
    {
        if (taskbar[i].kind != kind) continue;
        if (kind != TB_CUSTOM) return 1;
        if (strcmp(taskbar[i].title, title ? title : "") == 0 &&
            strcmp(taskbar[i].command, command ? command : "") == 0 &&
            strcmp(taskbar[i].cwd, cwd ? cwd : "") == 0)
            return 1;
    }
    return 0;
}

/* ---------- where the icons are ----------------------------------------- */

static int number(const char** p)
{
    int v = 0;
    while (**p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0';
    return v;
}

static void load_places(void)
{
    static unsigned char text[TEXT_MAX];
    char path[180];
    unsigned int size = 0;

    loaded = 1;
    home_path(path, sizeof(path), ".desktop");
    if (!fs_path_is_file(path)) return;
    if (!fs_read_binary_path(path, text, sizeof(text) - 1, &size)) return;
    text[size < sizeof(text) ? size : sizeof(text) - 1] = '\0';
    const char* p = (const char*)text;
    while (*p && places < ICONS)
    {
        int n = 0;
        while (*p && *p != '|' && *p != '\n')
        {
            if (n + 1 < MAX_FILENAME) place[places].name[n++] = *p;
            p++;
        }
        place[places].name[n] = '\0';
        if (*p == '|') p++;
        place[places].x = number(&p);
        if (*p == '|') p++;
        place[places].y = number(&p);
        while (*p && *p++ != '\n') {}
        if (n) places++;
    }
}

static void put_number(char* out, int cap, int v)
{
    char t[12];
    int n = 11;
    t[n] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v && n);
    add(out, cap, t + n);
}

static void save_places(void)
{
    static char text[TEXT_MAX];
    char path[180];
    int n = 0;

    text[0] = '\0';
    for (int i = 0; i < places; i++)
    {
        add(text, sizeof(text), place[i].name);
        add(text, sizeof(text), "|");
        put_number(text, sizeof(text), place[i].x);
        add(text, sizeof(text), "|");
        put_number(text, sizeof(text), place[i].y);
        add(text, sizeof(text), "\n");
    }
    while (text[n]) n++;
    home_path(path, sizeof(path), ".desktop");
    fs_quiet = 1;
    fs_write_binary_path(path, (const unsigned char*)text, (unsigned int)n);
    fs_quiet = 0;
}

static int find_place(const char* name)
{
    for (int i = 0; i < places; i++)
        if (strcmp(place[i].name, name) == 0) return i;
    return -1;
}

static int taken(int count, int x, int y)
{
    for (int i = 0; i < count; i++)
        if (icon[i].x >= 0 && icon[i].x < x + 72 && x < icon[i].x + 72 &&
            icon[i].y < y + 58 && y < icon[i].y + 58)
            return 1;
    return 0;
}

static void layout(void)
{
    for (int i = 0; i < icons; i++)
    {
        int at = find_place(icon[i].name);
        icon[i].x = at < 0 ? -1 : place[at].x;
        icon[i].y = at < 0 ? 0 : place[at].y;
    }
    for (int i = 0; i < icons; i++)
    {
        if (icon[i].x >= 0) continue;
        for (int cell = 0; cell < ROWS * COLS; cell++)
        {
            int x = 8 + cell / ROWS * CELL_W;
            int y = 8 + cell % ROWS * CELL_H;
            if (!taken(icons, x, y)) { icon[i].x = x; icon[i].y = y; break; }
        }
    }
}

int desktop_scan(void)
{
    if (!loaded) load_places();
    home_path(folder, sizeof(folder), "Desktop");
    fs_quiet = 1;
    fs_ensure_dir_path(folder);
    fs_quiet = 0;

    icons = 0;
    for (int i = 0; i < BUILTINS; i++, icons++)
    {
        copy(icon[icons].name, MAX_FILENAME, builtin[i].name);
        icon[icons].kind = builtin[i].kind;
        icon[icons].dir = 0;
    }
    int dir = fs_resolve_dir_path(folder);
    for (int i = 1; dir >= 0 && i < fs_dir_cap && icons < ICONS; i++)
    {
        if (!directory[i].used || directory[i].parent != dir ||
            fs_entry_hidden(i)) continue;
        const char* name = directory[i].name;
        copy(icon[icons].name, MAX_FILENAME, name);
        icon[icons].dir = directory[i].type == FS_TYPE_DIR;
        icon[icons].kind =
            icon[icons].dir ? K_FOLDER :
            is_picture(name) ? K_PHOTO :
            has_ext(name, ".wav") ? K_MEDIA :
            has_ext(name, ".hc") || has_ext(name, ".nwo") ? K_PROGRAM :
            has_ext(name, ".obj") ? K_ENGINE : K_NOTEPAD;
        icons++;
    }
    layout();
    return icons;
}

const char* desktop_label(int i)
{
    static char label[12];
    if (i < 0 || i >= icons) return "";
    copy(label, sizeof(label), icon[i].name);
    int n = 0;
    while (icon[i].name[n]) n++;
    if (n > 10) { label[9] = '.'; label[10] = '.'; label[11] = '\0'; }
    return label;
}

int desktop_info(int i)
{
    if (i < 0 || i >= icons) return 0;
    return icon[i].kind * 16777216 + icon[i].x * 4096 + icon[i].y;
}

int desktop_flags(int i)
{
    if (i < BUILTINS || i >= icons) return 0;
    return 1 | (is_picture(icon[i].name) ? 2 : 0) | (icon[i].dir ? 4 : 0);
}

static void remember(const char* name, int x, int y)
{
    int at = find_place(name);
    if (at < 0)
    {
        if (places >= ICONS) return;
        at = places++;
        copy(place[at].name, MAX_FILENAME, name);
    }
    place[at].x = x;
    place[at].y = y;
}

void desktop_move(int i, int x, int y)
{
    if (i < 0 || i >= icons) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > 1280 - 64) x = 1280 - 64;
    if (y > 692 - 52) y = 692 - 52;
    icon[i].x = x;
    icon[i].y = y;
    /* pin every icon, so the others do not slide into the gap */
    for (int k = 0; k < icons; k++)
        remember(icon[k].name, icon[k].x, icon[k].y);
    save_places();
}

/* ---------- opening ------------------------------------------------------ */

static void full_path(char* out, int cap, const char* name)
{
    copy(out, cap, fs_current_path());
    add(out, cap, out[0] && out[1] ? "/" : "");
    add(out, cap, name);
}

/* Open a file of the current folder with whatever handles its type. */
int shell_open(const char* name)
{
    char path[256];

    if (!name || !name[0]) return GUI_NONE;
    if (has_ext(name, ".hc") || has_ext(name, ".nwo") ||
        has_ext(name, ".obj") || has_ext(name, ".wav") || is_picture(name))
    {
        desk_open_file(name, 0);
        return GUI_NONE;
    }
    full_path(path, sizeof(path), name);
    notepad_open(path);
    return GUI_NOTEPAD;
}

int desktop_open(int i)
{
    static const int window[BUILTINS] = { 1, -1, 2, 3, 4, 5, -1 };
    uint16_t saved = current_dir;
    int result = GUI_NONE;

    if (i < 0 || i >= icons) return GUI_NONE;
    if (i < BUILTINS)
    {
        if (i == 0) return 100;             /* Computer: the list of disks */
        if (i == 2) notepad_open(0);
        if (i == 1) desk_app(DESK_APP_PROMPT, 0);
        if (i == 6) desk_app(DESK_APP_ENGINE, 0);
        return window[i];
    }
    int dir = fs_resolve_dir_path(folder);
    if (dir < 0) return GUI_NONE;
    current_dir = (uint16_t)dir;
    if (icon[i].dir)
    {
        fs_quiet = 1;
        fs_cd(icon[i].name);
        fs_quiet = 0;
        return GUI_COMPUTER;                /* stay there */
    }
    result = shell_open(icon[i].name);
    current_dir = saved;
    return result;
}

int desktop_open_notepad(int i)
{
    char path[256];
    if (i < BUILTINS || i >= icons || icon[i].dir) return GUI_NONE;
    copy(path, sizeof(path), folder);
    add(path, sizeof(path), "/");
    add(path, sizeof(path), icon[i].name);
    notepad_open(path);
    return GUI_NOTEPAD;
}

int desktop_open_paint(const char* name)
{
    char path[256];
    full_path(path, sizeof(path), name);
    desk_app(DESK_APP_PAINT, path);
    return GUI_NONE;
}

void desktop_action(int i, int what)
{
    uint16_t saved = current_dir;
    int dir = fs_resolve_dir_path(folder);

    if (dir < 0) return;
    if (what == 5) { places = 0; save_places(); return; }
    current_dir = (uint16_t)dir;
    if (what == 0 || what == 1)
    {
        char name[MAX_FILENAME];
        copy(name, sizeof(name), nwf_dialog_input(
                 what ? "New text file" : "New folder",
                 what ? "note.txt" : "folder"));
        for (int k = 0; name[k]; k++)
            if (name[k] == ' ' || name[k] == '/') name[k] = '_';
        if (name[0] && fs_find(name) < 0)
        {
            fs_quiet = 1;
            if (what) fs_create(name);
            else fs_mkdir(name);
            fs_quiet = 0;
        }
    }
    else if (i >= BUILTINS && i < icons)
    {
        if (what == 2)
        {
            char name[MAX_FILENAME];
            copy(name, sizeof(name),
                 nwf_dialog_input("Rename", icon[i].name));
            if (name[0] && nwf_fs_rename(icon[i].name, name) > 0)
                remember(name, icon[i].x, icon[i].y);
            save_places();
        }
        if (what == 3 && nwf_dialog_confirm("Delete this item?"))
            nwf_fs_delete(icon[i].name);
        if (what == 4)
            desktop_open_paint(icon[i].name);
    }
    current_dir = saved;
}
