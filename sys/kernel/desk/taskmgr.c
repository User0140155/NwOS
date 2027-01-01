/* Processes and kernel-service inventory for the NwOS Task Manager.
 * NwOS is a monolithic kernel: service rows are subsystems, not independent
 * schedulable processes. Metrics unavailable at this layer are shown as --. */
#include "../nwos_internal.h"
#include "../fb.h"
#include "../memory/pmm.h"
#include "desk.h"

const char* nwf_dialog_input(const char* prompt, const char* initial);
int nwf_cpu_load(void);

#define ROWS (DESK_SLOTS + 5 + 10)
#define ROW_H 16

enum { ROW_TASK, ROW_WINDOW, ROW_SYSTEM, ROW_SERVICE };

typedef struct {
    int kind, id;
    char name[40];
    const char* status;
    int cpu, ram, disk, gpu; /* percentages; -1 means not measured */
    unsigned long long bytes;
} taskmgr_row;

static taskmgr_row row[ROWS];
static int rows, chosen_kind = -1, chosen_id;
static int windows;
static int area_x, area_y, area_w, area_h;
static int load;
static unsigned long long sampled;
static char status_line[96];

unsigned long long timer_ms(void);

static void copy(char* out, int cap, const char* s)
{
    int n = 0;
    if (cap <= 0) return;
    while (s && s[n] && n + 1 < cap) { out[n] = s[n]; n++; }
    out[n] = '\0';
}
static void add(char* out, int cap, const char* s)
{
    int n = 0;
    while (n < cap && out[n]) n++;
    if (n < cap) copy(out + n, cap - n, s);
}
static void number(char* out, int cap, unsigned long long v)
{
    char t[24]; int n = 23; t[n] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v && n > 0);
    add(out, cap, t + n);
}
static void put(int kind, int id, const char* name, const char* status,
                int cpu, int ram, int disk, int gpu, unsigned long long bytes)
{
    if (rows >= ROWS) return;
    row[rows].kind = kind; row[rows].id = id;
    copy(row[rows].name, sizeof(row[rows].name), name);
    row[rows].status = status;
    row[rows].cpu = cpu; row[rows].ram = ram;
    row[rows].disk = disk; row[rows].gpu = gpu;
    row[rows++].bytes = bytes;
}
static int percent_of_ram(unsigned long long bytes)
{
    unsigned long long total = pmm_total_bytes();
    if (!total) return -1;
    unsigned long long pct = bytes * 100ull / total;
    return pct > 100 ? 100 : (int)pct;
}
static void scan(void)
{
    static const char* const window[] = { "", "Computer", "Notepad",
        "Calculator", "Settings", "TaskManager" };
    static const char* const service[] = {
        "Kernel", "MemoryManager", "Filesystem", "Desktop",
        "Display", "Input", "Network", "Audio", "ShellRuntime"
    };
    unsigned long long now = timer_ms();
    if (!sampled || now - sampled >= 1000) { load = nwf_cpu_load(); sampled = now; }
    rows = 0;
    for (int i = 0; i < DESK_SLOTS; i++)
    {
        desk_proc p; char name[40];
        if (!desk_proc_info(i, &p)) continue;
        if (!desk_task_name(i, name, sizeof(name))) copy(name, sizeof(name), "Process");
        put(ROW_TASK, i, name, p.graphics ? "Graphics" : "Running",
            p.cpu, percent_of_ram(p.bytes), p.disk, -1, p.bytes);
    }
    for (int i = 1; i <= 5; i++)
        if (windows & (1 << i))
            put(ROW_WINDOW, i, window[i], "Window", -1, -1, -1, -1, 0);
    for (int i = 0; i < 9; i++)
        put(ROW_SERVICE, i, service[i], "Kernel service", -1, -1, -1, -1, 0);
    put(ROW_SYSTEM, 0, "SystemTotal", "Aggregate", load, -1, -1, -1,
        pmm_used_bytes());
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
    int n = 0; while (label[n]) n++;
    fb_draw_rect(x, y, w, 24, 0x00000000);
    fb_draw_rect(x, y, w - 1, 23, 0x00FFFFFF);
    fb_draw_rect(x + 1, y + 1, w - 2, 22, 0x00808080);
    fb_draw_rect(x + 1, y + 1, w - 3, 21, 0x00C0C0C0);
    fb_draw_text(x + (w - n * 8) / 2, y + 8, label,
                 enabled ? 0x00000000 : 0x00808080);
}
static void metric(char* out, int cap, int value)
{
    out[0] = '\0';
    if (value < 0) { add(out, cap, "--"); return; }
    number(out, cap, (unsigned int)value); add(out, cap, "%");
}

void taskmgr_draw(int x, int y, int w, int h)
{
    area_x = x; area_y = y; area_w = w; area_h = h;
    scan();

    int top = y + 36;
    int gpu_x = x + w - 58, disk_x = x + w - 110;
    int ram_x = x + w - 162, cpu_x = x + w - 214;
    int status_x = x + w - 320;
    fb_draw_rect(x + 8, top, w - 16, h - 108, 0x00FFFFFF);
    fb_draw_rect(x + 8, top, w - 16, 18, 0x00C0C0C0);
    fb_draw_text(x + 16, top + 5, "Name", 0x00000000);
    fb_draw_text(status_x, top + 5, "Status", 0x00000000);
    fb_draw_text(cpu_x + 2, top + 5, "CPU%", 0x00000000);
    fb_draw_text(ram_x + 2, top + 5, "RAM%", 0x00000000);
    fb_draw_text(disk_x + 2, top + 5, "DiskIO%", 0x00000000);
    fb_draw_text(gpu_x + 2, top + 5, "GPU%", 0x00000000);

    int at = selected();
    for (int i = 0; i < rows && 20 + (i + 1) * ROW_H <= h - 108; i++)
    {
        int ey = top + 20 + i * ROW_H;
        uint32_t color = 0;
        if (i == at) { fb_draw_rect(x + 10, ey, w - 20, ROW_H, 0x00000080); color = 0x00FFFFFF; }
        char name[40], text[24];
        int room = (status_x - x - 24) / 8;
        copy(name, room > 0 && room < 39 ? room + 1 : 40, row[i].name);
        fb_draw_text(x + 16, ey + 4, name, color);
        fb_draw_text(status_x, ey + 4, row[i].status, color);
        metric(text, sizeof(text), row[i].cpu); fb_draw_text(cpu_x + 2, ey + 4, text, color);
        metric(text, sizeof(text), row[i].ram); fb_draw_text(ram_x + 2, ey + 4, text, color);
        metric(text, sizeof(text), row[i].disk); fb_draw_text(disk_x + 2, ey + 4, text, color);
        metric(text, sizeof(text), row[i].gpu); fb_draw_text(gpu_x + 2, ey + 4, text, color);
    }

    char line[112] = "Processes: ";
    int programs = 0;
    for (int i = 0; i < rows; i++) programs += row[i].kind == ROW_TASK;
    number(line, sizeof(line), programs); add(line, sizeof(line), "   CPU: ");
    number(line, sizeof(line), load); add(line, sizeof(line), "%   RAM: ");
    number(line, sizeof(line), pmm_used_bytes() >> 20);
    add(line, sizeof(line), " / "); number(line, sizeof(line), pmm_total_bytes() >> 20);
    add(line, sizeof(line), " MB");
    fb_draw_text(x + 12, y + h - 64, line, 0x00000000);
    fb_draw_text(x + 12, y + h - 50, status_line, 0x00800000);
    button(x + 12, y + h - 32, 120, "New task...", 1);
    button(x + w - 132, y + h - 32, 120, "End task",
           at >= 0 && (row[at].kind == ROW_TASK || row[at].kind == ROW_WINDOW));
}

static int end_task(void)
{
    int at = selected(); status_line[0] = '\0';
    if (at < 0) copy(status_line, sizeof(status_line), "Choose a process first.");
    else if (row[at].kind == ROW_SYSTEM || row[at].kind == ROW_SERVICE)
        copy(status_line, sizeof(status_line), "Protected kernel service; it is not a separate process.");
    else if (row[at].kind == ROW_WINDOW)
    {
        chosen_kind = -1;
        return row[at].id;
    }
    else
    {
        int result = desk_terminate_slot(row[at].id, 0, 0);
        if (result < 0) copy(status_line, sizeof(status_line), "Cannot terminate this task here.");
        else copy(status_line, sizeof(status_line), "Termination requested (grace period: 1.5 s).");
        chosen_kind = -1;
    }
    return 0;
}
static void new_task(void)
{
    char command[160];
    status_line[0] = '\0';
    copy(command, sizeof(command), nwf_dialog_input("Command to run (for example: help)", ""));
    if (!command[0]) return;
    uint16_t saved = current_dir;
    fs_enter_user_home();
    if (desk_spawn(command, 0, command) < 0)
        copy(status_line, sizeof(status_line), "Cannot start: too many programs or not enough memory.");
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
        int i = (my - first) / ROW_H; status_line[0] = '\0';
        if (i < rows) choose(i); else chosen_kind = -1;
    }
    return 0;
}
int taskmgr_key(int key)
{
    int at = selected(); if (!rows) return 0;
    if (key == KEY_UP) choose(at > 0 ? at - 1 : 0);
    if (key == KEY_DOWN) choose(at < 0 ? 0 : at + 1 < rows ? at + 1 : at);
    if (key == KEY_DELETE) return end_task();
    return 0;
}
