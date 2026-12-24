#include "nwos_internal.h"

/* Binary rootfs archive produced by tools/gen_rootfs.py:
 *   "NWRFS000", u32 version, u32 file_count,
 *   then for each file: u32 path_len, u32 data_len, path, data (little endian).
 */

#define NWOS_ROOTFS_MODULE  "nwos-rootfs-image"
#define NWOS_ROOTFS_VERSION 1u

static const char nwos_rootfs_magic[8] = {
    'N', 'W', 'R', 'F', 'S', '0', '0', '0'
};

static unsigned int fs_rootfs_u32(const unsigned char* p)
{
    return (unsigned int)p[0] |
           ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) |
           ((unsigned int)p[3] << 24);
}

int fs_rootfs_open(fs_rootfs_iter_t* it)
{
    const unsigned char* data = 0;
    unsigned int size = 0;
    unsigned int count;

    if (it == 0)
        return 0;

    it->pos = 0;
    it->end = 0;
    it->remaining = 0;

    if (!installer_find_multiboot_module(NWOS_ROOTFS_MODULE, &data, &size))
        return 0;

    if (size < 16u)
        return 0;

    for (unsigned int i = 0; i < 8u; i++)
    {
        if (data[i] != (unsigned char)nwos_rootfs_magic[i])
            return 0;
    }

    if (fs_rootfs_u32(data + 8u) != NWOS_ROOTFS_VERSION)
        return 0;

    count = fs_rootfs_u32(data + 12u);
    if (count > 1000000u)
        return 0;

    it->pos = data + 16u;
    it->end = data + size;
    it->remaining = count;
    return 1;
}

int fs_rootfs_next(fs_rootfs_iter_t* it, char* path_out,
                   unsigned int path_cap,
                   const unsigned char** data_out, unsigned int* size_out)
{
    unsigned int path_len;
    unsigned int data_len;
    unsigned int avail;

    if (it == 0 || it->remaining == 0 || path_out == 0 || data_out == 0 ||
        size_out == 0 || path_cap == 0)
        return 0;

    if ((unsigned int)(it->end - it->pos) < 8u)
    {
        it->remaining = 0;
        return 0;
    }

    path_len = fs_rootfs_u32(it->pos);
    data_len = fs_rootfs_u32(it->pos + 4u);
    it->pos += 8u;
    avail = (unsigned int)(it->end - it->pos);

    if (path_len == 0 || path_len >= path_cap ||
        path_len > avail || data_len > avail - path_len)
    {
        it->remaining = 0;
        return 0;
    }

    for (unsigned int i = 0; i < path_len; i++)
        path_out[i] = (char)it->pos[i];
    path_out[path_len] = '\0';

    *data_out = it->pos + path_len;
    *size_out = data_len;

    it->pos += path_len + data_len;
    it->remaining--;
    return 1;
}
