#include "nwos_internal.h"

unsigned long long timer_ms(void);
extern int gui_term_capture;

/* ------------------------------------------------------------------ */
/* rename <old> <new>                                                   */
/* ------------------------------------------------------------------ */

static void skip_spaces(const char** p)
{
    while (**p == ' ' || **p == '\t') (*p)++;
}

static int token_copy(const char** p, char* dst, int cap)
{
    int n = 0;
    skip_spaces(p);
    while (**p && **p != ' ' && **p != '\t' && **p != '"' && n < cap - 1)
        dst[n++] = *(*p)++;
    dst[n] = '\0';
    return n;
}

void cmd_rename(const char* args)
{
    char old_name[MAX_FILENAME];
    char new_name[MAX_FILENAME];
    const char* p = args;

    if (!token_copy(&p, old_name, sizeof(old_name)) ||
        !token_copy(&p, new_name, sizeof(new_name)))
    {
        print_error("Usage: rename <old> <new>\n");
        script_command_failed = 1;
        return;
    }

    if (nwf_fs_rename(old_name, new_name))
    {
        print_success("Renamed '");
        print_success(old_name);
        print_success("' to '");
        print_success(new_name);
        print_success("'.\n");
    }
    else
    {
        print_error("rename: cannot rename '");
        print_error(old_name);
        print_error("' to '");
        print_error(new_name);
        print_error("'.\n");
        script_command_failed = 1;
    }
}

/* ------------------------------------------------------------------ */
/* search <name> - scan every accessible filesystem                     */
/* ------------------------------------------------------------------ */

static int ascii_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static int name_contains(const char* name, const char* needle)
{
    const char* s;

    if (!name || !needle) return 0;
    if (needle[0] == '\0') return 1;

    for (s = name; *s; s++)
    {
        const char* n = needle;
        const char* t = s;

        while (*n && *t && ascii_lower(*n) == ascii_lower(*t))
        {
            n++;
            t++;
        }
        if (*n == '\0') return 1;
    }
    return 0;
}

static void search_print(const char* prefix, const char* name)
{
    print("  ");
    if (prefix && prefix[0])
    {
        print(prefix);
        print("/");
    }
    print(name);
    putchar_os('\n');
}

typedef struct {
    int ram_mode;
    int drive;
    unsigned int part_lba;
    fs_sb_t sb;
    int sb_ok;
    int sb_committed;
} search_ctx_t;

static void search_ctx_save(search_ctx_t* c)
{
    c->ram_mode = fs_ram_mode;
    c->drive = fs_current_drive;
    c->part_lba = fs_part_lba;
    c->sb = fs_sb;
    c->sb_ok = fs_sb_ok;
    c->sb_committed = fs_sb_committed;
}

static void search_ctx_restore(search_ctx_t* c)
{
    fs_ram_mode = c->ram_mode;
    fs_current_drive = c->drive;
    fs_part_lba = c->part_lba;
    fs_sb = c->sb;
    fs_sb_ok = c->sb_ok;
    fs_sb_committed = c->sb_committed;
    fs_fat_invalidate();
}

/* Scan the currently-loaded directory[] (RAM root filesystem). */
static int search_loaded(const char* query, const char* label)
{
    int found = 0;

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used && name_contains(directory[i].name, query))
        {
            search_print(label, directory[i].name);
            found++;
        }
    }
    return found;
}

/* Scan raw on-disk directory entries of one drive. */
static int search_disk(int idx, const char* query)
{
    search_ctx_t saved;
    unsigned int count, pos;
    unsigned int base;
    char prefix[4];
    int found = 0;

    if (idx < 0 || idx >= ata_drive_count()) return 0;
    base = fs_drive_fs_base(idx);
    if (base == 0xFFFFFFFFu) return 0;

    search_ctx_save(&saved);
    fs_ram_mode = 0;
    fs_current_drive = idx;
    fs_part_lba = base;

    if (fs_sb_load() != 0)
    {
        search_ctx_restore(&saved);
        return 0;
    }

    prefix[0] = (char)nwf_disk_letter(idx);
    prefix[1] = ':';
    prefix[2] = '\0';

    count = fs_sb.dir_size / (unsigned int)sizeof(DirEntry);

    for (pos = 0; pos < count; pos += 64)
    {
        DirEntry buffer[64];
        unsigned int n = count - pos;

        if (n > 64) n = 64;
        if (fs_chain_read(fs_sb.dir_first, pos * (unsigned int)sizeof(DirEntry),
                          (unsigned char*)buffer,
                          n * (unsigned int)sizeof(DirEntry)) != 0)
            break;

        for (unsigned int i = 0; i < n; i++)
        {
            unsigned int index = pos + i;
            if (index == 0 || !buffer[i].used) continue;
            if (name_contains(buffer[i].name, query))
            {
                search_print(prefix, buffer[i].name);
                found++;
            }
        }
    }

    search_ctx_restore(&saved);
    return found;
}

void cmd_search(const char* args)
{
    char query[128];
    const char* p = args;
    int total = 0;

    if (!token_copy(&p, query, sizeof(query)))
    {
        print_error("Usage: search <name>\n");
        script_command_failed = 1;
        return;
    }

    print("Searching for '");
    print(query);
    print("'...\n");

    if (fs_ram_mode)
        total += search_loaded(query, "");

    for (int i = 0; i < nwf_disk_count(); i++)
        total += search_disk(i, query);

    if (total == 0)
    {
        print("No matches found.\n");
        script_command_failed = 1;
    }
    else
    {
        print("\n");
        print_int(total);
        print(" match(es).\n");
    }
}

/* ------------------------------------------------------------------ */
/* photo [-watch] <file.png|file.jpg>                                   */
/* ------------------------------------------------------------------ */

static uint16_t photo_pixels[NW_IMAGE_MAX_PIXELS];
static unsigned char photo_file[512u * 1024u];

static int photo_try(const char* path, unsigned int* w, unsigned int* h)
{
    unsigned int size = 0;

    if (!fs_read_binary_path(path, photo_file, sizeof(photo_file), &size)) return 0;
    return nw_image_decode(photo_file, size, photo_pixels,
                           NW_IMAGE_MAX_PIXELS, w, h) == 0;
}

static int photo_is_absolute(const char* p)
{
    if (p[0] == '/') return 1;
    if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) &&
        p[1] == ':') return 1;
    return 0;
}

int photo_load(const char* path, unsigned int* w, unsigned int* h)
{
    char candidate[300];
    static const char* const prefixes[] = { "/", "/sys/", "/sys/images/", "" };
    unsigned int i;

    if (photo_try(path, w, h)) return 1;
    if (photo_is_absolute(path)) return 0;

    /* Bare names are convenient in the shell: find them in the usual
     * system folders as well as in the current directory. */
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++)
    {
        int n = 0;
        const char* p = prefixes[i];

        while (*p && n < (int)sizeof(candidate) - 1) candidate[n++] = *p++;
        p = path;
        while (*p && n < (int)sizeof(candidate) - 1) candidate[n++] = *p++;
        candidate[n] = '\0';

        if (photo_try(candidate, w, h)) return 1;
    }
    return 0;
}

void photo_show(const char* path, int watch)
{
    unsigned int w = 0, h = 0;
    int px, py;
    int scr_w, scr_h;
    unsigned long long last = 0;

    if (!photo_load(path, &w, &h))
    {
        print_error("photo: cannot open '");
        print_error(path);
        print_error("' (expected .png or .jpg).\n");
        script_command_failed = 1;
        return;
    }

    scr_w = (int)fb_get_width();
    scr_h = (int)fb_get_height();
    px = (scr_w - (int)w) / 2;
    py = (scr_h - (int)h) / 2;
    if (px < 0) px = 0;
    if (py < 0) py = 0;

    int in_gui = gui_term_capture;

    if (!in_gui)
        graphics_begin();
    fb_draw_wallpaper();
    fb_draw_glass(0, 0, scr_w, scr_h, 0, 0x000000, 140);
    fb_draw_window(px - 16, py - 40, (int)w + 32, (int)h + 56,
                   0x002BA3E6, watch ? "Photo - Watch" : "Photo");
    fb_draw_image_transparent(px, py, photo_pixels, (int)w, (int)h);
    fb_draw_text(px, py + (int)h + 12,
                 watch ? "Esc = close   R = reload" : "Any key = close",
                 0x00FFFFFF);
    fb_present();

    last = timer_ms();

    for (;;)
    {
        int key = watch ? keyboard_pollkey() : keyboard_getkey();

        if (key == KEY_ESC)
            break;
        if (!watch)
            break;
        if (key == 'r' || key == 'R' || timer_ms() - last > 2000)
        {
            /* Reload on R or auto-reload every two seconds in watch mode. */
            if (photo_load(path, &w, &h))
            {
                px = (scr_w - (int)w) / 2;
                py = (scr_h - (int)h) / 2;
                if (px < 0) px = 0;
                if (py < 0) py = 0;
                fb_draw_wallpaper();
                fb_draw_glass(0, 0, scr_w, scr_h, 0, 0x000000, 140);
                fb_draw_window(px - 16, py - 40, (int)w + 32, (int)h + 56,
                               0x002BA3E6, "Photo - Watch");
                fb_draw_image_transparent(px, py, photo_pixels, (int)w, (int)h);
                fb_draw_text(px, py + (int)h + 12,
                             "Esc = close   R = reload", 0x00FFFFFF);
                fb_present();
            }
            last = timer_ms();
        }
    }

    if (!in_gui)
        graphics_end();
}

void cmd_photo(const char* args)
{
    const char* p = args;
    char flag[16];
    int watch = 0;
    char path[256];

    skip_spaces(&p);
    if (strncmp(p, "-watch", 6) == 0 &&
        (p[6] == '\0' || p[6] == ' ' || p[6] == '\t' || p[6] == '"'))
    {
        watch = 1;
        p += 6;
    }

    /* Accept an optional quoted path. */
    skip_spaces(&p);
    if (*p == '"' || *p == '\'')
    {
        char quote = *p++;
        int n = 0;
        while (*p && *p != quote && n < (int)sizeof(path) - 1)
            path[n++] = *p++;
        path[n] = '\0';
        if (*p == quote) p++;
    }
    else
    {
        token_copy(&p, path, sizeof(path));
    }

    if (path[0] == '\0')
    {
        print_error("Usage: photo [-watch] <file.png|file.jpg>\n");
        script_command_failed = 1;
        return;
    }

    photo_show(path, watch);
}
