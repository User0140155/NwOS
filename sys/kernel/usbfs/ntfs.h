#ifndef NWOS_NTFS_H
#define NWOS_NTFS_H

#include <stdint.h>
#include "fat.h"                /* fat_dev, fat_entry, FAT_* codes */

/* Read-only NTFS: folders, plain, fragmented and sparse files. Compressed and
 * encrypted files are refused. Nothing is ever written. */

#define NTFS_RECORD_MAX 4096
#define NTFS_LIST_MAX   512             /* entries shown per folder */

typedef struct {
    fat_dev dev;
    int mounted;
    uint32_t start;                     /* first sector of the volume */
    uint32_t cluster;                   /* bytes */
    uint32_t record;                    /* bytes per MFT record */
    uint64_t clusters;
    uint64_t mft_lcn;
    char label[32];
    int free_known;
    uint64_t free_clusters;
    uint8_t mft0[NTFS_RECORD_MAX];      /* the MFT's own record */
} ntfs_volume;

int  ntfs_is_boot_sector(const uint8_t* sector);
int  ntfs_mount(ntfs_volume* v, const fat_dev* dev, uint32_t start);
int  ntfs_lookup(ntfs_volume* v, const char* path, fat_entry* out);
/* 1 = found, 0 = no more, <0 = error; entry->cluster holds the MFT record */
int  ntfs_list(ntfs_volume* v, const char* dir, int index, fat_entry* out);
long ntfs_read(ntfs_volume* v, const fat_entry* file, uint32_t offset,
               void* buffer, uint32_t length);
uint64_t ntfs_free_clusters(ntfs_volume* v);

#endif
