#include "recovery_internal.h"

static volume_t session_volume;
static uint16_t session_dir;

void vol_capture(volume_t* v)
{
    v->ram_mode = fs_ram_mode;
    v->drive = fs_current_drive;
    v->part_lba = fs_part_lba;
    v->sb = fs_sb;
    v->sb_ok = fs_sb_ok;
    v->sb_committed = fs_sb_committed;
}

void vol_use(const volume_t* v)
{
    fs_ram_mode = v->ram_mode;
    fs_current_drive = v->drive;
    fs_part_lba = v->part_lba;
    fs_sb = v->sb;
    fs_sb_ok = v->sb_ok;
    fs_sb_committed = v->sb_committed;
    fs_fat_invalidate();
}

int vol_open(volume_t* v, int drive, unsigned int base)
{
    fs_ram_mode = 0;
    fs_current_drive = drive;
    fs_part_lba = base;
    current_dir = 0;
    fs_load();
    if (!fs_sb_ok)
        return 0;
    vol_capture(v);
    return 1;
}

void session_begin(void)
{
    vol_capture(&session_volume);
    session_dir = current_dir;
}

void session_end(void)
{
    vol_use(&session_volume);
    fs_load();
    current_dir = (session_dir < fs_dir_cap && directory[session_dir].used)
        ? session_dir : 0;
}

unsigned int recovery_partition_lba(int drive)
{
    unsigned char mbr[512];

    if (ata_read_sector_d(drive, 0, mbr) != 0 ||
        mbr[510] != 0x55 || mbr[511] != 0xAA)
        return 0;

    for (int p = 0; p < 4; p++)
    {
        unsigned char* e = mbr + 446 + p * 16;
        if (e[4] == NWOS_PARTITION_TYPE)
            return *(unsigned int*)(e + 8);
    }
    return 0;
}

int recovery_has_root_dir(const char* name)
{
    for (int i = 1; i < fs_dir_cap; i++)
        if (directory[i].used && directory[i].parent == 0 &&
            directory[i].type == FS_TYPE_DIR &&
            strcmp(directory[i].name, name) == 0)
            return 1;
    return 0;
}

static unsigned int volume_seq(int drive, unsigned int base)
{
    unsigned char sector[512];

    if (ata_read_sector_d(drive, base + FS_MAGIC_LBA, sector) != 0)
        return 0;
    return *(unsigned int*)(sector + FS_SEQ_OFFSET);
}

int recovery_find_system(int exclude_drive, unsigned int* base_out)
{
    int best = -1;
    unsigned int best_seq = 0;

    for (int d = 0; d < ata_drive_count(); d++)
    {
        unsigned int base = fs_drive_fs_base(d);
        unsigned int seq;

        if (d == exclude_drive || base == 0xFFFFFFFFu)
            continue;
        seq = volume_seq(d, base);
        if (seq > best_seq)
        {
            best = d;
            best_seq = seq;
            *base_out = base;
        }
    }
    if (best >= 0)
        return best;

    for (int d = 0; d < ata_drive_count(); d++)
    {
        unsigned int lba = recovery_partition_lba(d);

        if (d != exclude_drive && lba != 0)
        {
            *base_out = lba;
            return d;
        }
    }
    return -1;
}

int recovery_broken_install(void)
{
    for (int d = 0; d < ata_drive_count(); d++)
    {
        unsigned int lba = recovery_partition_lba(d);

        if (lba != 0 && !fs_drive_has_fs_at(d, lba))
            return 1;
    }
    return 0;
}

int recovery_requested(void)
{
    const unsigned char* data;
    unsigned int size;

    return installer_find_multiboot_module(NWOS_RECOVERY_MODULE, &data, &size);
}

void recovery_print_drive(int drive)
{
    ata_drive_t* d = ata_get_drive(drive);
    unsigned int base = fs_drive_fs_base(drive);

    putchar_os(d->letter);
    print(":  ");
    print_size_human((unsigned long long)d->sectors * 512ULL);
    print("  ");
    print(d->model);
    print(base != 0xFFFFFFFFu ? "  [NwFS]" : "  [no NwOS filesystem]");
    putchar_os('\n');
}

int recovery_pick_drive(const char* prompt, const int* drives, int count)
{
    print(prompt);
    putchar_os('\n');
    for (int i = 0; i < count; i++)
    {
        print("  ");
        recovery_print_drive(drives[i]);
    }
    print("Press the disk letter (Esc cancels): ");

    for (;;)
    {
        int k = keyboard_getkey();

        if (k == 27 || k == KEY_ESC)
        {
            putchar_os('\n');
            return -1;
        }
        if (k >= 'a' && k <= 'z')
            k -= 'a' - 'A';
        for (int i = 0; i < count; i++)
        {
            if (ata_get_drive(drives[i])->letter == k)
            {
                putchar_os((uint32_t)k);
                putchar_os('\n');
                return drives[i];
            }
        }
    }
}

int recovery_confirm(const char* word)
{
    char answer[16];

    print("Type ");
    print(word);
    print(" to continue: ");
    read_line(answer, sizeof(answer));
    if (strcmp(answer, word) == 0)
        return 1;
    print("Cancelled.\n");
    return 0;
}
static int keep_existing(const char* path)
{
    return strcmp(path, "/sys/sys.conf") == 0 || strncmp(path, "/etc/", 5) == 0;
}
static int repair_system(void)
{
    volume_t vol;
    fs_rootfs_iter_t it;
    char path[256];
    char leaf[MAX_FILENAME];
    const unsigned char* data;
    unsigned int size, base = 0;
    int target, written = 0, failed = 0;

    if (!fs_rootfs_open(&it))
    {
        print_error("The boot media has no rootfs image. Boot the NwOS ISO.\n");
        return 0;
    }

    session_begin();
    target = recovery_find_system(-1, &base);
    if (target < 0)
    {
        print_error("No NwOS system disk found.\n");
        session_end();
        return 0;
    }

    print("Repair the system on:\n  ");
    recovery_print_drive(target);

    if (!fs_drive_has_fs_at(target, base))
    {
        print_error("Its filesystem is unreadable: it must be formatted.\n");
        if (!recovery_confirm("format") ||
            fs_install_format_partition(target, base) != 0)
        {
            session_end();
            return 0;
        }
        session_end();
        return 1;
    }

    if (!recovery_confirm("repair") || !vol_open(&vol, target, base))
    {
        session_end();
        return 0;
    }

    int dead = fs_find("death.bsod");
    if (dead >= 0)
    {
        fs_file_release(dead);
        fs_entry_clear(dead);
    }

    fs_ensure_dir_path("/sys/kernel");
    fs_ensure_dir_path("/sys/rootfs");
    fs_ensure_dir_path("/home/pkg");
    fs_ensure_dir_path("/bin");

    int had_config = fs_path_is_file("/sys/sys.conf");

    while (fs_rootfs_next(&it, path, sizeof(path), &data, &size))
    {
        int parent = fs_prepare_rootfs_path(path, leaf);

        if (parent < 0)
        {
            failed++;
            continue;
        }
        current_dir = (uint16_t)parent;
        if (keep_existing(path) && fs_find(leaf) >= 0)
            continue;
        if (fs_write_binary(leaf, data, size))
        {
            if (written++ % 8 == 0)
                putchar_os('.');
        }
        else
            failed++;
    }
    current_dir = 0;
    if (installer_find_multiboot_module("nwos-kernel-image", &data, &size) &&
        !fs_write_binary_path("/sys/kernel.elf", data, size))
        failed++;
    putchar_os('\n');

    current_dir = 0;
    fs_create_user_home();
    if (!had_config)
        print("Settings were reset to defaults. Set a root password: passwd\n");

    fs_save_directory();
    session_end();

    if (failed)
    {
        print_error("Some system files could not be written (disk full?).\n");
        return 0;
    }
    print_success("System files reinstalled.\n");
    return 1;
}

static void wait_and_reboot(void)
{
    print("\nPress any key to reboot.\n");
    keyboard_getkey();
    reboot();
}
static int recovery_authorized(void)
{
    volume_t vol;
    unsigned int base = 0;
    int target;

    session_begin();
    target = recovery_find_system(-1, &base);
    if (target >= 0 && fs_drive_has_fs_at(target, base) &&
        vol_open(&vol, target, base) && recovery_has_root_dir("sys"))
        settings_load();
    session_end();

    return cmd_sudo || !root_password_is_set() || authenticate_root_password();
}

void recovery_screen(const char* reason)
{
    for (;;)
    {
        clear();
        set_color(TERM_COLOR_LIGHT_CYAN);
        print("\n  ====================  NwOS RECOVERY  ====================\n\n");
        set_color(TERM_COLOR_YELLOW);
        print("  ");
        print(reason);
        print("\n\n");
        set_color(TERM_COLOR_WHITE);
        print("  [1] Restore from a .sysback backup\n");
        print("  [2] Repair: reinstall system files (keeps your files)\n");
        print("  [3] Continue booting (or boot menu if no system)\n");
        print("  [4] Reboot\n\n");
        set_color(base_color);

        int k = keyboard_getkey();

        if (k == '3')
        {
            clear();
            return;
        }
        if (k == '4')
            reboot();
        if (k != '1' && k != '2')
            continue;

        if (recovery_authorized() &&
            (k == '1' ? sysback_restore() : repair_system()))
            wait_and_reboot();

        print("\nPress any key to go back.\n");
        keyboard_getkey();
    }
}

static int require_root(void)
{
    return cmd_sudo || authenticate_root_password();
}

void cmd_backup_before(void)
{
    if (require_root() && !sysback_create())
        script_command_failed = 1;
}

void cmd_restore(void)
{
    if (!require_root())
        return;
    if (!sysback_restore())
    {
        script_command_failed = 1;
        return;
    }
    if (!fs_ram_mode)
        wait_and_reboot();
    print("Restart without the ISO to boot the restored system.\n");
}

void cmd_backups(void)
{
    sysback_list();
}

void cmd_recovery(void)
{
    if (require_root())
        recovery_screen("Opened from the shell. Choose 3 to return.");
}
