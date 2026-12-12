#include "nwos_internal.h"

/* Small disk-info API used by the NWO VM for NwC's nw::disk_* built-ins. */

int nwf_disk_count(void)
{
    int count = ata_drive_count();

    /* The RAM root filesystem is always visible as C:, even without a disk. */
    if (fs_ram_mode && count < 1) count = 1;
    return count;
}

int nwf_disk_letter(int idx)
{
    ata_drive_t* d = ata_get_drive(idx);

    if (fs_ram_mode && idx == 0 && !d) return 'C';
    return d ? (int)(unsigned char)d->letter : 0;
}

unsigned int nwf_disk_total_mb(int idx)
{
    ata_drive_t* d = ata_get_drive(idx);

    if (d)
        return (unsigned int)(((unsigned long long)d->sectors * 512ULL) / SIZE_MB);

    if (fs_ram_mode && idx == 0 && fs_sb_ok)
        return (unsigned int)(((unsigned long long)fs_sb.total *
                               fs_sb.csec * 512ULL) / SIZE_MB);

    return 0;
}

int nwf_disk_used_percent(int idx)
{
    fs_usage_t usage;

    if (fs_ram_mode && idx == 0 && fs_usage_current(&usage))
        return (int)usage.used_percent;

    if (!fs_drive_usage(idx, &usage)) return -1;
    return (int)usage.used_percent;
}

int nwf_disk_free_mb(int idx)
{
    fs_usage_t usage;

    if (fs_ram_mode && idx == 0 && fs_usage_current(&usage))
        return (int)(usage.free_bytes / SIZE_MB);

    if (!fs_drive_usage(idx, &usage)) return 0;
    return (int)(usage.free_bytes / SIZE_MB);
}

int nwf_disk_has_fs(int idx)
{
    if (fs_ram_mode && idx == 0) return 1;
    return fs_drive_has_fs(idx) ? 1 : 0;
}

int nwf_disk_change(int idx)
{
    return fs_change_drive(idx);
}

const char* nwf_disk_model(int idx)
{
    ata_drive_t* d = ata_get_drive(idx);
    return d ? d->model : "";
}
