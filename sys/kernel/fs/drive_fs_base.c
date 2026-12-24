#include "nwos_internal.h"

#define FS_PART_START_LBA 2048u

static void fs_bytes_zero(unsigned char* p, unsigned int n);

/* The RAM disk is built from 1 MiB logical windows backed by physically
 * contiguous memory regions.  Chunking avoids requiring one huge contiguous
 * DMA32 allocation and allows hundreds of megabytes of RAM disk on ordinary
 * machines.  Regions can also be borrowed from boot modules (e.g. the rootfs
 * image) so their memory is reused instead of allocated twice. */
static unsigned char fs_ram_static[FS_RAM_LBAS * 512];
static unsigned char* fs_ram_chunks[FS_RAM_MAX_CHUNKS];
static unsigned int fs_ram_chunk_offsets[FS_RAM_MAX_CHUNKS];
static unsigned char fs_ram_chunk_owned[FS_RAM_MAX_CHUNKS];
unsigned int fs_ram_chunk_count;

uint16_t current_dir = 0;

int fs_view_root = 0;

int fs_current_drive = 0;
int fs_quiet = 0;

void fs_view_reset(void)
{
    fs_view_root = 0;
}

int fs_view_is_base(void)
{
    return fs_view_root == 0;
}

int fs_ram_mode = 0;
unsigned int fs_part_lba = 0;
int fs_live_build = 0;
unsigned char* fs_ram_disk = fs_ram_static;
unsigned int fs_ram_lbas = FS_RAM_LBAS;

static void fs_bytes_zero(unsigned char* p, unsigned int n)
{
    for (unsigned int i = 0; i < n; i++) p[i] = 0;
}

void fs_ram_reset(void)
{
    for (unsigned int i = 0; i < fs_ram_chunk_count; i++)
    {
        unsigned char* chunk = fs_ram_chunks[i];

        fs_ram_chunks[i] = 0;
        fs_ram_chunk_offsets[i] = 0;
        if (fs_ram_chunk_owned[i])
            fs_mem_free(chunk, FS_RAM_CHUNK_BYTES);
        fs_ram_chunk_owned[i] = 0;
    }
    fs_ram_chunk_count = 0;
    fs_ram_lbas = 0;
    fs_ram_disk = fs_ram_static;
}

int fs_ram_add_region(unsigned char* ptr, unsigned int bytes, int owned)
{
    unsigned char* p = ptr;
    unsigned int remaining = bytes;

    if (ptr == 0 || bytes == 0)
        return -1;

    while (remaining > 0)
    {
        uintptr_t addr = (uintptr_t)p;
        unsigned int off = (unsigned int)(addr & 4095u);
        unsigned int take = FS_RAM_CHUNK_BYTES - off;
        unsigned int index = fs_ram_chunk_count;

        if (index >= FS_RAM_MAX_CHUNKS)
            return -1;

        if (take > remaining)
            take = remaining;

        fs_ram_chunks[index] = (unsigned char*)(addr & ~(uintptr_t)4095u);
        fs_ram_chunk_offsets[index] = off;
        fs_ram_chunk_owned[index] = (unsigned char)(owned ? 1 : 0);
        fs_ram_chunk_count = index + 1;
        p += take;
        remaining -= take;
    }

    fs_ram_lbas = fs_ram_chunk_count * FS_RAM_CHUNK_SECTORS;
    fs_ram_disk = fs_ram_chunks[0] + fs_ram_chunk_offsets[0];
    return 0;
}

int fs_ram_add_chunk(unsigned char* ptr)
{
    return fs_ram_add_region(ptr, FS_RAM_CHUNK_BYTES, 1);
}

void fs_ram_use_static(unsigned int chunk_count)
{
    unsigned int max_chunks = (FS_RAM_LBAS * 512u) / FS_RAM_CHUNK_BYTES;

    fs_ram_reset();
    if (chunk_count == 0 || chunk_count > max_chunks)
        chunk_count = max_chunks;

    for (unsigned int i = 0; i < chunk_count; i++)
    {
        fs_ram_chunks[i] = fs_ram_static + i * FS_RAM_CHUNK_BYTES;
        fs_ram_chunk_offsets[i] = 0;
        fs_ram_chunk_owned[i] = 0;
    }

    fs_ram_chunk_count = chunk_count;
    fs_ram_lbas = chunk_count * FS_RAM_CHUNK_SECTORS;
    fs_ram_disk = fs_ram_static;
}

static unsigned char* fs_ram_lba_ptr(unsigned int lba)
{
    unsigned long long abs = (unsigned long long)fs_part_lba + lba;
    unsigned int index;

    if (abs >= fs_ram_lbas)
        return 0;

    index = (unsigned int)(abs / FS_RAM_CHUNK_SECTORS);
    return fs_ram_chunks[index] + fs_ram_chunk_offsets[index] +
           (unsigned int)(abs % FS_RAM_CHUNK_SECTORS) * 512u;
}

int fs_read_lba(unsigned int lba, unsigned char* buf)
{
    if (buf == 0) return -1;

    if (fs_ram_mode)
    {
        unsigned char* src = fs_ram_lba_ptr(lba);

        if (src == 0)
        {
            fs_bytes_zero(buf, 512);
            return -1;
        }

        for (unsigned int i = 0; i < 512; i++) buf[i] = src[i];

        return 0;
    }

    if (ata_drive_count() == 0) return -1;
    if (fs_current_drive < 0 || fs_current_drive >= ata_drive_count()) return -1;

    return ata_read_sector_d(fs_current_drive, fs_part_lba + lba, buf);
}

int fs_write_lba(unsigned int lba, const unsigned char* buf)
{
    if (buf == 0) return -1;

    if (fs_ram_mode)
    {
        unsigned char* dst = fs_ram_lba_ptr(lba);

        if (dst == 0) return -1;

        for (unsigned int i = 0; i < 512; i++) dst[i] = buf[i];

        return 0;
    }

    if (ata_drive_count() == 0) return -1;
    if (fs_current_drive < 0 || fs_current_drive >= ata_drive_count()) return -1;

    return ata_write_sector_d(fs_current_drive, fs_part_lba + lba, buf);
}

int fs_drive_has_fs_at(int idx, unsigned int base)
{
    unsigned char sector[512];

    if (idx < 0 || idx >= ata_drive_count()) return 0;
    if (ata_read_sector_d(idx, base + FS_MAGIC_LBA, sector) != 0) return 0;

    return *(unsigned int*)sector == FS_MAGIC_VALUE &&
           *(unsigned int*)(sector + FS_VER_OFFSET) == FS_FORMAT_VER;
}

unsigned int fs_drive_fs_base(int idx)
{
    unsigned char mbr[512];

    if (idx < 0 || idx >= ata_drive_count()) return 0xFFFFFFFFu;

    if (ata_read_sector_d(idx, 0, mbr) == 0 &&
        mbr[510] == 0x55 && mbr[511] == 0xAA)
    {
        for (int p = 0; p < 4; p++)
        {
            unsigned char* entry = mbr + 446 + p * 16;

            if (entry[4] == 0) continue;

            unsigned int start =
                (unsigned int)entry[8] |
                ((unsigned int)entry[9] << 8) |
                ((unsigned int)entry[10] << 16) |
                ((unsigned int)entry[11] << 24);

            if (start == 0) continue;

            if (fs_drive_has_fs_at(idx, start)) return start;
        }
    }

    if (fs_drive_has_fs_at(idx, 0)) return 0;

    return 0xFFFFFFFFu;
}
