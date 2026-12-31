#ifndef NWOS_FAT_H
#define NWOS_FAT_H

#include <stdint.h>

#define FAT_NAME_MAX 128

typedef struct {
    int (*read)(void* ctx, uint32_t lba, uint32_t count, void* buffer);
    int (*write)(void* ctx, uint32_t lba, uint32_t count, const void* buffer);
    void* ctx;
    uint32_t sectors;
} fat_dev;

typedef struct {
    fat_dev dev;
    int type;
    uint32_t start;             /* first sector of the volume */
    uint32_t fat_start, fat_sectors, fats;
    uint32_t root_start, root_sectors;      /* FAT16 */
    uint32_t root_cluster;                  /* FAT32 */
    uint32_t data_start, clusters, per_cluster;
    uint32_t free_clusters, next_free;
    uint32_t fsinfo;            /* sector, 0 = none */
    char label[12];
    uint32_t cache_lba;         /* one FAT sector */
    int cache_valid, cache_dirty;
    uint8_t cache[512];
} fat_volume;

typedef struct {
    char name[FAT_NAME_MAX];
    int is_dir;
    uint32_t size;
    uint32_t cluster;
} fat_entry;

enum { FAT_OK = 0, FAT_EIO = -1, FAT_ENOENT = -2, FAT_EFULL = -3,
       FAT_ENAME = -4, FAT_EKIND = -5 };

int  fat_mount(fat_volume* v, const fat_dev* dev);      /* FAT_OK or error */

int  fat_lookup(fat_volume* v, const char* path, fat_entry* out);
int  fat_list(fat_volume* v, const char* dir, int index, fat_entry* out);
/* bytes read, or <0 */
long fat_read(fat_volume* v, const fat_entry* file, uint32_t offset,
              void* buffer, uint32_t length);
/* create or replace a file */
int  fat_write_file(fat_volume* v, const char* path, const void* data,
                    uint32_t size);
int  fat_mkdir(fat_volume* v, const char* path);
int  fat_remove(fat_volume* v, const char* path);       /* files only */
const char* fat_error(int code);

#endif
