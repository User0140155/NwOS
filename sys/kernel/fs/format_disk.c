#define NWOS_INCLUDE_ROOTFS_DATA_H
#include "nwos_internal.h"

static int fs_format_layout_only(int drive_idx)
{
    fs_set_drive(drive_idx);

    unsigned int seq = fs_max_seq() + 1;
    unsigned int total = fs_total_sectors_here();

    if (fs_format_layout(total) != 0)
    {
        print_error("Cannot format: the volume is too small.\n");
        return -1;
    }

    for (int i = 0; i < fs_dir_cap; i++)
        fs_entry_clear(i);

    directory[0].used = 1;
    directory[0].type = FS_TYPE_DIR;
    directory[0].parent = 0;
    strcpy(directory[0].name, "/");
    directory[0].size = 0;
    directory[0].first = 0;

    current_dir = 0;
    fs_mark_formatted(seq);
    return 0;
}

void fs_format_disk_empty(void)
{
    fs_quiet = 1;
    if (fs_format_layout_only(fs_current_drive) != 0)
    {
        fs_quiet = 0;
        return;
    }
    /* minimal dirs for scratch mode */
    fs_mkdir("sys");
    fs_mkdir("home");
    fs_mkdir("bin");
    /* convenience dirs matching requested layout */
    {
        uint16_t saved = current_dir;
        int sysd = fs_resolve_dir_path("/sys");
        if (sysd >= 0) {
            current_dir = (uint16_t)sysd;
            fs_mkdir("kernel");
            fs_mkdir("rootfs");
            current_dir = saved;
        }
    }
    fs_mkdir("etc");
    fs_mkdir("tmp");
    fs_save_directory();
    fs_quiet = 0;
    current_dir = 0;
}

void fs_format_disk(int drive_idx) {
    fs_quiet = 1;

    if (fs_format_layout_only(drive_idx) != 0)
    {
        fs_quiet = 0;
        return;
    }

    fs_mkdir("sys");
    fs_mkdir("home");
    fs_mkdir("bin");
    {
        uint16_t saved = current_dir;
        int sysd = fs_resolve_dir_path("/sys");
        if (sysd >= 0) {
            current_dir = (uint16_t)sysd;
            fs_mkdir("kernel");
            fs_mkdir("rootfs");
            current_dir = saved;
        }
    }

    for (int i = 0; i < ROOTFS_FILE_COUNT; i++)
    {
        const char* path = rootfs_files[i].path;
        const unsigned char* data = rootfs_files[i].data;
        unsigned int size = rootfs_files[i].size;

        char file_name[MAX_FILENAME];

        int parent = fs_prepare_rootfs_path(path, file_name);

        if (parent < 0)
        {
            print_error("Cannot prepare rootfs path: ");
            print(path);
            putchar_os('\n');
            continue;
        }

        current_dir = (uint16_t)parent;

        if (!fs_live_build)
        {
            print("    [");
            print_int(i + 1);
            print("/");
            print_int(ROOTFS_FILE_COUNT);
            print("] ");
            print(path);
            print("  (");
            print_int((int)size);
            print(" bytes)\n");
        }

        if (fs_find(file_name) != -1)
            continue;

        fs_create(file_name);

        int idx = fs_find(file_name);

        if (idx == -1)
        {
            print_error("Cannot create file: ");
            print(path);
            putchar_os('\n');
            continue;
        }

        if (!fs_write_binary(file_name, data, size))
        {
            print_error("Disk write failed: ");
            print(path);
            putchar_os('\n');
            continue;
        }
    }

    current_dir = 0;

    /* ensure /home/pkg exists for package manager */
    {
        uint16_t saved = current_dir;
        int homed = fs_resolve_dir_path("/home");
        if (homed >= 0) { current_dir = (uint16_t)homed; fs_mkdir("pkg"); current_dir = saved; }
    }

    fs_save_directory();

    fs_quiet = 1;

    int home_ok = fs_create_user_home();

    settings_save();

    fs_quiet = 0;
    current_dir = 0;

    if (home_ok < 0)
        print_error("Warning: could not create user home directory.\n");

    if (!fs_live_build)
        print_success("Filesystem formatted. Rootfs installed.\n");
}
