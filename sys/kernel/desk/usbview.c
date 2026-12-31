/* The flash drive page of the Computer window. */
#include "../nwos_internal.h"
#include "../fb.h"
#include "../usbfs/usbfs.h"
#include "../../../drivers/usb/msd.h"
#include "desk.h"
#include "shell_apps.h"

const char* nwf_dialog_input(const char* prompt, const char* initial);
int nwf_dialog_confirm(const char* message);

#define ENTRIES 200

static int drive;
static char folder[256] = "/";
static struct { char name[FAT_NAME_MAX]; int dir; uint32_t size; } entry[ENTRIES];
static int entries, top, chosen = -1;
static char status[80];
static int area_x, area_y, area_w, area_h;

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

static void join(char* out, int cap, const char* dir, const char* name)
{
    copy(out, cap, dir);
    int n = 0;
    while (out[n]) n++;
    if (!n || out[n - 1] != '/') add(out, cap, "/");
    add(out, cap, name);
}

static void scan(void)
{
    fat_entry e;

    entries = top = 0;
    chosen = -1;
    if (!usbfs_kind(drive)) return;
    for (int i = 0; entries < ENTRIES && usbfs_list(drive, folder, i, &e) == 1; i++)
    {
        if (e.name[0] == '.') continue;
        copy(entry[entries].name, FAT_NAME_MAX, e.name);
        entry[entries].dir = e.is_dir;
        entry[entries++].size = e.size;
    }
}

void usbview_open(int which)
{
    drive = which;
    copy(folder, sizeof(folder), "/");
    status[0] = '\0';
    scan();
}

static void home_path(char* out, int cap, const char* leaf)
{
    uint16_t saved = current_dir;
    fs_enter_user_home();
    join(out, cap, fs_current_path(), leaf);
    current_dir = saved;
}

/* copy the chosen file into ~/USB; its path goes to `to` */
static int fetch(char* to, int cap)
{
    char from[256], dir[200], name[MAX_FILENAME];
    const char* error = "";

    if (chosen < 0 || chosen >= entries || entry[chosen].dir)
    {
        copy(status, sizeof(status), "Choose a file first.");
        return 0;
    }
    home_path(dir, sizeof(dir), "USB");
    fs_quiet = 1;
    fs_ensure_dir_path(dir);
    fs_quiet = 0;
    usbfs_short_name(entry[chosen].name, name, sizeof(name));
    join(to, cap, dir, name);
    join(from, sizeof(from), folder, entry[chosen].name);
    if (!usbfs_import(drive, from, to, &error))
    {
        copy(status, sizeof(status), error);
        return 0;
    }
    return 1;
}

static int open_chosen(void)
{
    char to[256], dir[200], name[MAX_FILENAME];

    if (chosen < 0 || chosen >= entries) return GUI_NONE;
    if (entry[chosen].dir)
    {
        char next[256];
        join(next, sizeof(next), folder, entry[chosen].name);
        copy(folder, sizeof(folder), next);
        scan();
        return GUI_NONE;
    }
    if (!fetch(to, sizeof(to))) return GUI_NONE;
    home_path(dir, sizeof(dir), "USB");
    usbfs_short_name(entry[chosen].name, name, sizeof(name));
    uint16_t saved = current_dir;
    int at = fs_resolve_dir_path(dir);
    if (at < 0) return GUI_NONE;
    current_dir = (uint16_t)at;
    int result = shell_open(name);
    current_dir = saved;
    return result;
}

static void send(void)
{
    char from[200], to[256];
    const char* error = "";

    copy(from, sizeof(from), nwf_dialog_input("NwOS file to copy here", "/home/"));
    if (!from[0]) return;
    const char* name = from;
    for (const char* p = from; *p; p++)
        if (*p == '/') name = p + 1;
    join(to, sizeof(to), folder, name);
    if (usbfs_export(drive, from, to, &error))
    {
        scan();
        copy(status, sizeof(status), "Copied to the flash drive.");
    }
    else
        copy(status, sizeof(status), error);
}

static void raised(int x, int y, int w, int h)
{
    fb_draw_rect(x, y, w, h, 0x00000000);
    fb_draw_rect(x, y, w - 1, h - 1, 0x00FFFFFF);
    fb_draw_rect(x + 1, y + 1, w - 2, h - 2, 0x00808080);
    fb_draw_rect(x + 1, y + 1, w - 3, h - 3, 0x00DFDFDF);
    fb_draw_rect(x + 2, y + 2, w - 4, h - 4, 0x00C0C0C0);
}

static void button(int x, int y, int w, const char* label)
{
    int n = 0;
    while (label[n]) n++;
    raised(x, y, w, 24);
    fb_draw_text(x + (w - n * 8) / 2, y + 8, label, 0x00000000);
}

static void number(char* out, int cap, uint32_t v)
{
    char t[12];
    int n = 11;
    t[n] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    add(out, cap, t + n);
}

static int rows(void) { return (area_h - 98) / 20; }

/* x..h is the window below its title bar */
void usbview_draw(int x, int y, int w, int h)
{
    area_x = x; area_y = y; area_w = w; area_h = h;
    fb_draw_rect(x, y, w, h, 0x00C0C0C0);
    button(x + 8, y + 6, 70, "Back");
    button(x + 82, y + 6, 60, "Up");
    button(x + 146, y + 6, 70, "Open");
    button(x + 220, y + 6, 130, "Copy to NwOS");
    if (usbfs_kind(drive) != USBFS_NTFS)
        button(x + 354, y + 6, 130, "Copy here...");
    button(x + 488, y + 6, 80, "Refresh");

    fb_draw_rect(x + 8, y + 36, w - 16, 20, 0x00FFFFFF);
    char line[96] = "";
    add(line, sizeof(line), drive < usbfs_count() ? usbfs_label(drive)
                                                  : "(removed)");
    if (usbfs_kind(drive) == USBFS_NTFS)
        add(line, sizeof(line), " [NTFS, read-only]");
    add(line, sizeof(line), ": ");
    add(line, sizeof(line), folder);
    if ((w - 32) / 8 < 95) line[(w - 32) / 8] = '\0';
    fb_draw_text(x + 14, y + 42, line, 0x00000000);

    fb_draw_rect(x + 8, y + 60, w - 16, h - 84, 0x00FFFFFF);
    if (!usbfs_kind(drive))
        fb_draw_text(x + 20, y + 72, "No FAT16/FAT32/NTFS drive here.",
                     0x00808080);
    else if (!entries)
        fb_draw_text(x + 20, y + 72, "This folder is empty.", 0x00808080);
    for (int i = 0; i < rows() && top + i < entries; i++)
    {
        int at = top + i, ey = y + 64 + i * 20;
        uint32_t color = 0;
        if (at == chosen)
        {
            fb_draw_rect(x + 10, ey, w - 20, 20, 0x00000080);
            color = 0x00FFFFFF;
        }
        if (entry[at].dir)
        {
            fb_draw_rect(x + 18, ey + 4, 6, 2, 0x00808000);
            fb_draw_rect(x + 18, ey + 6, 14, 10, 0x00E8D070);
        }
        else
            fb_draw_rect(x + 20, ey + 3, 10, 14, 0x00808080);
        char name[96];
        int room = (w - 160) / 8;
        copy(name, room > 0 && room < 95 ? room + 1 : 96, entry[at].name);
        fb_draw_text(x + 40, ey + 6, name, color);
        if (!entry[at].dir)
        {
            char size[24] = "";
            number(size, sizeof(size), (entry[at].size + 1023) / 1024);
            add(size, sizeof(size), " KB");
            fb_draw_text(x + w - 100, ey + 6, size, color);
        }
    }
    fb_draw_text(x + 12, y + h - 16, status, 0x00800000);
}

/* returns GUI_NOTEPAD etc., 100 = back to the list of disks */
int usbview_click(int mx, int my)
{
    int x = area_x, y = area_y;

    status[0] = '\0';
    if (my >= y + 6 && my < y + 30)
    {
        if (mx >= x + 8 && mx < x + 78) return 100;
        if (mx >= x + 82 && mx < x + 142)
        {
            int cut = 0;
            for (int i = 0; folder[i]; i++)
                if (folder[i] == '/') cut = i;
            folder[cut ? cut : 1] = '\0';
            scan();
        }
        if (mx >= x + 146 && mx < x + 216) return open_chosen();
        if (mx >= x + 220 && mx < x + 350)
        {
            char to[256];
            if (fetch(to, sizeof(to)))
            {
                copy(status, sizeof(status), "Copied to ");
                add(status, sizeof(status), to);
            }
        }
        if (mx >= x + 354 && mx < x + 484 && usbfs_kind(drive) != USBFS_NTFS)
            send();
        if (mx >= x + 488 && mx < x + 568) scan();
        return GUI_NONE;
    }
    if (my >= y + 64 && my < y + 64 + rows() * 20 && mx >= x + 8 &&
        mx < x + area_w - 8)
    {
        int at = top + (my - y - 64) / 20;
        if (at >= entries) { chosen = -1; return GUI_NONE; }
        if (entry[at].dir || at == chosen)      /* second click opens */
        {
            chosen = at;
            return open_chosen();
        }
        chosen = at;
    }
    return GUI_NONE;
}

void usbview_wheel(int notches)
{
    top -= notches * 3;
    if (top > entries - 1) top = entries - 1;
    if (top < 0) top = 0;
}
