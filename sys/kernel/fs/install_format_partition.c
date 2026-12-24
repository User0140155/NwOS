#define NWOS_INCLUDE_ROOTFS_DATA_H
#include "nwos_internal.h"

#ifndef NWOS_EMBEDDED_SYS_CONF
#define NWOS_EMBEDDED_SYS_CONF ""
#endif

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
    char value[80];

    if (cfg_find_key(NWOS_EMBEDDED_SYS_CONF, "lang", value, sizeof(value)) ||
        cfg_find_key(NWOS_EMBEDDED_SYS_CONF, "lang_def", value, sizeof(value)))
        ui_lang_set(value);
}

static void fs_ram_init_common(void)
{
    unsigned long long free_bytes;
    unsigned long long target;
    unsigned long long allocated = 0;
    unsigned int static_chunks = (FS_RAM_LBAS * 512u) / FS_RAM_CHUNK_BYTES;
    const unsigned char* rootfs_ptr = 0;
    unsigned int rootfs_size = 0;
    unsigned int rootfs_windows;

    fs_ram_mode = 1;
    fs_part_lba = 0;
    fs_current_drive = 0;
    fs_ram_reset();

    free_bytes = pmm_is_ready() ? pmm_total_free_bytes() : 0;
    if (!installer_find_multiboot_module("nwos-rootfs-image",
                                         &rootfs_ptr, &rootfs_size))
    {
        rootfs_ptr = 0;
        rootfs_size = 0;
    }

    /* Allocate most of the free RAM for writable filesystem space, leaving
     * room for the directory table and kernel allocations.  When the rootfs
     * GRUB module is present its pages are appended to the RAM disk below,
     * so the archive is copied once instead of being stored twice. */
    target = (free_bytes * 75ull) / 100ull;

    if (rootfs_size != 0)
    {
        unsigned long long needed = (unsigned long long)rootfs_size + 16ull * 1024ull * 1024ull;
        if (target < needed)
            target = needed;
    }

    if (free_bytes > 8ull * 1024ull * 1024ull &&
        target > free_bytes - 8ull * 1024ull * 1024ull)
        target = free_bytes - 8ull * 1024ull * 1024ull;

    if (target < (unsigned long long)FS_RAM_LBAS * 512ull)
        target = (unsigned long long)FS_RAM_LBAS * 512ull;

    if (target > (unsigned long long)FS_RAM_MAX_CHUNKS * FS_RAM_CHUNK_BYTES)
        target = (unsigned long long)FS_RAM_MAX_CHUNKS * FS_RAM_CHUNK_BYTES;

    while (allocated + FS_RAM_CHUNK_BYTES <= target &&
           fs_ram_chunk_count < FS_RAM_MAX_CHUNKS)
    {
        unsigned char* mem = (unsigned char*)fs_mem_alloc(FS_RAM_CHUNK_BYTES);

        if (mem == 0)
            break;

        if (fs_ram_add_chunk(mem) != 0)
        {
            fs_mem_free(mem, FS_RAM_CHUNK_BYTES);
            break;
        }

        allocated += FS_RAM_CHUNK_BYTES;
    }

    /* Borrow the boot module's physical pages as the tail of the RAM disk.
     * The rootfs installer reads from this region and writes file data into
     * the lower (freshly allocated) region, so the source is not overwritten
     * before it is consumed. */
    rootfs_windows = (rootfs_size + FS_RAM_CHUNK_BYTES - 1u) / FS_RAM_CHUNK_BYTES + 1u;
    if (rootfs_ptr != 0 && rootfs_size != 0 &&
        fs_ram_chunk_count + rootfs_windows <= FS_RAM_MAX_CHUNKS)
        (void)fs_ram_add_region((unsigned char*)rootfs_ptr, rootfs_size, 0);

    if (fs_ram_chunk_count == 0)
        fs_ram_use_static(static_chunks);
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
