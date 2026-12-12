#define NWOS_INCLUDE_ROOTFS_DATA_H
#include "nwos_internal.h"

static unsigned long long install_disk_usage(void);

int fs_install_format_partition(int drive_idx, unsigned int partition_lba)
{
    int saved_live_build;

    if (drive_idx < 0 || drive_idx >= ata_drive_count())
        return -1;

    fs_ram_mode = 0;
    fs_set_drive(drive_idx);
    fs_part_lba = partition_lba;

    saved_live_build = fs_live_build;
    fs_live_build = 1;
    fs_format_disk(drive_idx);
    fs_live_build = saved_live_build;
    return fs_drive_has_fs_at(drive_idx, partition_lba) ? 0 : -1;
}

void fs_format(void) {
    fs_format_disk(fs_current_drive);
}

unsigned int fs_layout_sectors(void)
{
    return FS_MIN_SECTORS;
}

static void fs_live_apply_embedded_language(void)
{
    char buffer[SETTINGS_MAX];
    char value[80];
    unsigned int size;

    for (int i = 0; i < ROOTFS_FILE_COUNT; i++)
    {
        if (strcmp(rootfs_files[i].path, "/sys/sys.conf") != 0)
            continue;

        size = rootfs_files[i].size;
        if (size >= sizeof(buffer)) size = sizeof(buffer) - 1;
        for (unsigned int j = 0; j < size; j++)
            buffer[j] = (char)rootfs_files[i].data[j];
        buffer[size] = '\0';

        if (cfg_find_key(buffer, "lang", value, sizeof(value)) ||
            cfg_find_key(buffer, "lang_def", value, sizeof(value)))
            ui_lang_set(value);
        return;
    }
}

static void fs_ram_init_common(void)
{
    static const unsigned int mb_sizes[] = { 64, 32, 16, 8 };

    fs_ram_mode = 1;
    fs_part_lba = 0;
    fs_current_drive = 0;

    int fresh = 0;

    if (fs_ram_lbas <= FS_RAM_LBAS)
    {
        for (unsigned int k = 0; k < 4; k++)
        {
            unsigned long bytes = (unsigned long)mb_sizes[k] * 1024ul * 1024ul;
            unsigned char* mem = (unsigned char*)fs_mem_alloc(bytes);

            if (mem != 0)
            {
                fs_ram_disk = mem;
                fs_ram_lbas = (unsigned int)(bytes / 512ul);
                fresh = 1;
                break;
            }
        }
    }

    if (!fresh)
    {
        for (unsigned long i = 0; i < (unsigned long)fs_ram_lbas * 512ul; i++)
            fs_ram_disk[i] = 0;
    }
}

void fs_live_init(void)
{
    fs_ram_init_common();

    cfg_require_login = 0;
    cfg_setup_complete = 1;

    /* fs_format_disk() rebuilds sys.conf from defaults; keep the language
     * selected in the embedded configuration instead of resetting to English. */
    fs_live_apply_embedded_language();

    fs_live_build = 1;
    fs_format_disk(0);
    fs_live_build = 0;

    current_dir = 0;
}

void fs_scratch_init(void)
{
    fs_ram_init_common();

    /* scratch mode: no preconfigured accounts/configs */
    cfg_strcpy(cfg_user, "user", sizeof(cfg_user));
    cfg_strcpy(cfg_hostname, "nwos", sizeof(cfg_hostname));
    cfg_strcpy(cfg_os, OS_NAME, sizeof(cfg_os));
    cfg_strcpy(cfg_lang, "en", sizeof(cfg_lang));
    cfg_strcpy(cfg_prompt_tpl, "usr@nwos~$", sizeof(cfg_prompt_tpl));
    cfg_root_salt[0] = '\0';
    cfg_root_hash[0] = '\0';
    cfg_require_login = 0;
    cfg_setup_complete = 0;
    shell_p = 4;
    base_color = TERM_COLOR_LIGHT_GRAY;
    prompt_color = TERM_COLOR_CYAN;
    nw_install_from_scratch = 1;
    nw_install_target_disk = 0;

    /* minimal FS: no rootfs, no configs, no kernel.elf */
    fs_live_build = 1;
    fs_quiet = 1;
    /* format empty layout */
    fs_format_disk_empty();
    fs_quiet = 0;
    fs_live_build = 0;

    current_dir = 0;
}

static unsigned long long install_disk_usage(void)
{
    return (unsigned long long)fs_layout_sectors() * 512ULL;
}
