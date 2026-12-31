/* The Processes page of the Task Manager window. */
#include "../nwos_internal.h"
#include "../fb.h"
#include "../memory/pmm.h"
#include "desk.h"

const char* nwf_dialog_input(const char* prompt, const char* initial);
int nwf_cpu_load(void);

#define ROWS (DESK_SLOTS + 6)
#define ROW_H 20

enum { ROW_TASK, ROW_WINDOW, ROW_SYSTEM };

static struct
{
    int kind, id;                   /* task slot or window id */
    char name[40];
    const char* status;
    int cpu;                        /* percent, -1: part of the system */
    unsigned long long bytes;
} row[ROWS];

static int rows, chosen_kind = -1, chosen_id;
static int windows;                 /* bit n: built-in window n is open */
static int area_x, area_y, area_w, area_h;
static int load;                    /* whole machine, sampled once a second */
static unsigned long long sampled;
static char status_line[64];

unsigned long long timer_ms(void);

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

static void number(char* out, int cap, unsigned long long v)
{
    char t[24];
    int n = 23;
    t[n] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    add(out, cap, t + n);
}

static void put(int kind, int id, const char* name, const char* status,
                int cpu, unsigned long long bytes)
{
    if (rows >= ROWS) return;
    row[rows].kind = kind;
    row[rows].id = id;
    copy(row[rows].name, sizeof(row[rows].name), name);
    row[rows].status = status;
    row[rows].cpu = cpu;
    row[rows++].bytes = bytes;
}

static void scan(void)
{
    static const char* const window[] = { "", "Computer", "Notepad",
        "Calculator", "Settings", "Task Manager" };
    unsigned long long now = timer_ms(), tasks_bytes = 0;
    int tasks_cpu = 0;

    if (!sampled || now - sampled >= 1000) { load = nwf_cpu_load(); sampled = now; }
    rows = 0;
    for (int i = 0; i < DESK_SLOTS; i++)
    {
        desk_proc p;
        if (!desk_proc_info(i, &p)) continue;
        put(ROW_TASK, i, p.title, p.graphics ? "Graphics" : "Running",
            p.cpu, p.bytes);
        tasks_cpu += p.cpu;
        tasks_bytes += p.bytes;
    }
    for (int i = 1; i <= 5; i++)
        if (windows & (1 << i))
            put(ROW_WINDOW, i, window[i], "Window", -1, 0);
    unsigned long long used = pmm_used_bytes();
    put(ROW_SYSTEM, 0, "NwOS System (kernel, desktop)", "System",
        load > tasks_cpu ? load - tasks_cpu : 0,
        used > tasks_bytes ? used - tasks_bytes : 0);
}

static int selected(void)
{
    for (int i = 0; i < rows; i++)
        if (row[i].kind == chosen_kind && row[i].id == chosen_id) return i;
    return -1;
}

static void choose(int i) { chosen_kind = row[i].kind; chosen_id = row[i].id; }

void taskmgr_windows(int mask) { windows = mask; }

static void button(int x, int y, int w, const char* label, int enabled)
{
    int n = 0;
    while (label[n]) n++;
    fb_draw_rect(x, y, w, 24, 0x00000000);
    fb_draw_rect(x, y, w - 1, 23, 0x00FFFFFF);
    fb_draw_rect(x + 1, y + 1, w - 2, 22, 0x00808080);
    fb_draw_rect(x + 1, y + 1, w - 3, 21, 0x00C0C0C0);
    fb_draw_text(x + (w - n * 8) / 2, y + 8, label,
                 enabled ? 0x00000000 : 0x00808080);
}

/* x..h is the window below its title bar; the tabs take the first 32 rows */
void taskmgr_draw(int x, int y, int w, int h)
{
    area_x = x; area_y = y; area_w = w; area_h = h;
    scan();

    int top = y + 36, cpu_x = x + w - 210, mem_x = x + w - 130;
    int status_x = cpu_x - 90;
    fb_draw_rect(x + 8, top, w - 16, h - 108, 0x00FFFFFF);
    fb_draw_rect(x + 8, top, w - 16, 18, 0x00C0C0C0);
    fb_draw_text(x + 16, top + 5, "Name", 0x00000000);
    fb_draw_text(status_x, top + 5, "Status", 0x00000000);
    fb_draw_text(cpu_x + 16, top + 5, "CPU", 0x00000000);
    fb_draw_text(mem_x + 40, top + 5, "Memory", 0x00000000);

    int at = selected();
    for (int i = 0; i < rows && 20 + (i + 1) * ROW_H <= h - 108; i++)
    {
        int ey = top + 20 + i * ROW_H;
        uint32_t color = 0;
        if (i == at)
        {
            fb_draw_rect(x + 10, ey, w - 20, ROW_H, 0x00000080);
            color = 0x00FFFFFF;
        }
        char name[40];
        int room = (status_x - x - 24) / 8;
        copy(name, room > 0 && room < 39 ? room + 1 : 40, row[i].name);
        fb_draw_text(x + 16, ey + 6, name, color);
        fb_draw_text(status_x, ey + 6, row[i].status, color);

        char text[24] = "";
        if (row[i].cpu < 0) add(text, sizeof(text), "-");
        else { number(text, sizeof(text), row[i].cpu); add(text, sizeof(text), " %"); }
        fb_draw_text(cpu_x + 16, ey + 6, text, color);

        text[0] = '\0';
        if (row[i].kind == ROW_WINDOW) add(text, sizeof(text), "in system");
        else { number(text, sizeof(text), row[i].bytes >> 10); add(text, sizeof(text), " KB"); }
        fb_draw_text(mem_x + 16, ey + 6, text, color);
    }

    char line[96] = "Programs: ";
    int programs = 0;
    for (int i = 0; i < rows; i++) programs += row[i].kind == ROW_TASK;
    number(line, sizeof(line), programs);
    add(line, sizeof(line), " of ");
    number(line, sizeof(line), DESK_SLOTS);
    add(line, sizeof(line), "   CPU: ");
    number(line, sizeof(line), load);
    add(line, sizeof(line), "%   Memory: ");
    number(line, sizeof(line), pmm_used_bytes() >> 20);
    add(line, sizeof(line), " of ");
    number(line, sizeof(line), pmm_total_bytes() >> 20);
    add(line, sizeof(line), " MB");
    fb_draw_text(x + 12, y + h - 64, line, 0x00000000);
    fb_draw_text(x + 12, y + h - 50, status_line, 0x00800000);

    button(x + 12, y + h - 32, 120, "New task...", 1);
    button(x + w - 132, y + h - 32, 120, "End task",
           at >= 0 && row[at].kind != ROW_SYSTEM);
}

/* returns the built-in window the desktop has to close, or 0 */
static int end_task(void)
{
    int at = selected();
    status_line[0] = '\0';
    if (at < 0) copy(status_line, sizeof(status_line), "Choose a process first.");
    else if (row[at].kind == ROW_SYSTEM)
        copy(status_line, sizeof(status_line), "The system cannot be ended.");
    else if (row[at].kind == ROW_WINDOW)
    {
        chosen_kind = -1;
        return row[at].id;
    }
    else
    {
        desk_kill(row[at].id);
        chosen_kind = -1;
    }
    return 0;
}

static void new_task(void)
{
    char command[160];

    status_line[0] = '\0';
    copy(command, sizeof(command),
         nwf_dialog_input("Command to run (for example: help)", ""));
    if (!command[0]) return;
    uint16_t saved = current_dir;
    fs_enter_user_home();
    if (desk_spawn(command, 0, command) < 0)
        copy(status_line, sizeof(status_line),
             "Cannot start: too many programs or not enough memory.");
    current_dir = saved;
}

int taskmgr_click(int mx, int my)
{
    int x = area_x, y = area_y, w = area_w, h = area_h;

    if (my >= y + h - 32 && my < y + h - 8)
    {
        if (mx >= x + 12 && mx < x + 132) new_task();
        else if (mx >= x + w - 132 && mx < x + w - 12) return end_task();
        return 0;
    }
    int first = y + 56;
    if (mx >= x + 8 && mx < x + w - 8 && my >= first && my < y + h - 72)
    {
        int i = (my - first) / ROW_H;
        status_line[0] = '\0';
        if (i < rows) choose(i);
        else chosen_kind = -1;
    }
    return 0;
}

int taskmgr_key(int key)
{
    int at = selected();
    if (!rows) return 0;
    if (key == KEY_UP) choose(at > 0 ? at - 1 : 0);
    if (key == KEY_DOWN) choose(at < 0 ? 0 : at + 1 < rows ? at + 1 : at);
    if (key == KEY_DELETE) return end_task();
    return 0;
}
