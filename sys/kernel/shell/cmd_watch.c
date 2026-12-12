#include "nwos_internal.h"

/*
 * watch -disk <view>
 *
 * NwOS keeps every mounted medium in one directory table, but the shell only
 * ever "sees" one disk view at a time.  The default view is the root of the
 * active ATA disk; `watch -disk cdrom0/` jails the shell inside a connected
 * ISO image, and `watch -disk C:/` returns to a disk's base tree.
 */

static int watch_ci_equal(const char* a, const char* b)
{
    while (*a && *b)
    {
        char ca = *a;
        char cb = *b;

        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');

        if (ca != cb)
            return 0;

        a++;
        b++;
    }

    return *a == *b;
}

static int watch_ci_starts(const char* text, const char* prefix)
{
    while (*prefix)
    {
        char ca = *text;
        char cb = *prefix;

        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');

        if (ca != cb)
            return 0;

        text++;
        prefix++;
    }

    return 1;
}

static void watch_print_current(void)
{
    print("  Current view: ");

    if (!fs_view_is_base())
    {
        int slot = cdrom_media_slot_for_root(fs_view_root);

        if (slot >= 0)
        {
            print(cdrom_media_label(slot));
            print(":/  ");
            print(cdrom_media_source(slot));
            putchar_os('\n');
            return;
        }

        print("/ (custom)\n");
        return;
    }

    putchar_os(fs_get_drive_letter());
    print(":/\n");
}

static void watch_list(void)
{
    int n = ata_drive_count();

    watch_print_current();
    putchar_os('\n');

    print_title("=== DISK VIEWS ===\n\n");

    for (int i = 0; i < n; i++)
    {
        ata_drive_t* d = ata_get_drive(i);
        int active = fs_view_is_base() && i == fs_current_drive;

        if (active)
            set_color(TERM_COLOR_LIGHT_GREEN);
        else
            set_color(base_color);

        print("  ");
        putchar_os(d->letter);
        print(":");

        if (active)
            print(" *");

        set_color(base_color);
        print("   ");
        print(disk_position_name(d));
        putchar_os('\n');
    }

    for (int i = 0; i < CDROM_VIEW_MAX; i++)
    {
        int root = cdrom_media_root_slot(i);

        if (root < 0)
            continue;

        if (root == fs_view_root)
            set_color(TERM_COLOR_LIGHT_GREEN);
        else
            set_color(base_color);

        print("  ");
        print(cdrom_media_label(i));
        print(":/");

        if (root == fs_view_root)
            print(" *");

        set_color(base_color);
        print("   ");
        print(cdrom_media_source(i));
        putchar_os('\n');
    }

    putchar_os('\n');
    print("  * = active view\n");
    print("  'watch -disk C:/'      switches to a disk's base tree\n");
    print("  'watch -disk cdrom0/'  browses a connected ISO image\n");
    putchar_os('\n');
}

static void watch_usage(void)
{
    print("Usage: watch -disk [<view>]\n");
    print("  watch -disk            list disk views\n");
    print("  watch -disk C:/        use the first disk's base tree\n");
    print("  watch -disk cdrom0/    browse a connected ISO image\n");
}

static const char* watch_skip_spaces(const char* p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

void cmd_watch(const char* args)
{
    const char* p = args ? args : "";
    char target[MAX_FILENAME + 4];
    int length = 0;

    p = watch_skip_spaces(p);

    if (*p == '\0')
    {
        watch_list();
        return;
    }

    if (watch_ci_equal(p, "-list") || watch_ci_equal(p, "list"))
    {
        watch_list();
        return;
    }

    if (!watch_ci_starts(p, "-disk"))
    {
        watch_usage();
        return;
    }

    p += 5;

    if (*p != ' ' && *p != '\t' && *p != '\0')
    {
        watch_usage();
        return;
    }

    p = watch_skip_spaces(p);

    if (*p == '\0')
    {
        watch_list();
        return;
    }

    while (*p && *p != ' ' && *p != '\t' && length < (int)sizeof(target) - 1)
        target[length++] = *p++;

    target[length] = '\0';

    while (*p == ' ' || *p == '\t')
        p++;

    if (*p != '\0')
    {
        watch_usage();
        return;
    }

    /* Strip a trailing slash so "C:/" and "cdrom0/" compare cleanly. */
    while (length > 1 && target[length - 1] == '/')
        target[--length] = '\0';

    if (watch_ci_starts(target, "cdrom"))
    {
        int root = cdrom_media_root_by_label(target);

        if (root < 0)
        {
            print_error("watch: no such connected medium: ");
            print_error(target);
            print_error("\n  Type 'watch -disk' to list views.\n");
            return;
        }

        fs_view_root = root;
        current_dir = (uint16_t)root;

        print_success("Switched to ISO view ");
        print(target);
        print("/\n");
        print("  'cd ..' stays inside the image; 'watch -disk ");
        putchar_os(fs_get_drive_letter());
        print(":/' returns to the disk.\n");
        return;
    }

    /* A single letter, optionally followed by a colon, selects an ATA disk. */
    if (length >= 1 &&
        ((target[0] >= 'A' && target[0] <= 'Z') ||
         (target[0] >= 'a' && target[0] <= 'z')) &&
        (target[1] == '\0' || (target[1] == ':' && target[2] == '\0')))
    {
        int idx = fs_drive_index_by_letter(target[0]);

        if (idx < 0)
        {
            print_error("watch: unknown disk: ");
            print_error(target);
            print_error("\n");
            return;
        }

        if (idx == fs_current_drive)
        {
            /* The live RAM disk is the active "disk" even when the physical
             * drive has no NwFS, so do not probe it again. */
            fs_view_reset();
            current_dir = 0;
        }
        else if (fs_change_drive(idx) != 0)
        {
            print_error("watch: that disk has no " OS_NAME " filesystem.\n");
            return;
        }
        else
        {
            /* fs_change_drive() already reloaded the tree and reset the view. */
            fs_view_reset();
            current_dir = 0;
        }

        print_success("Switched to disk view ");
        print(target);
        if (target[1] == ':')
            print("/");
        else
            print(":/");
        putchar_os('\n');
        return;
    }

    print_error("watch: unknown disk view: ");
    print_error(target);
    print_error("\n  Type 'watch -disk' to list views.\n");
}
