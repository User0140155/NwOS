/* File access for HolyC programs: FOpen() / FByte(). */
#include "../nwos_internal.h"

int fs_resolve_dir_path(const char* path);

static int hc_index = -1;

int vm_hc_open(const char* path)
{
    char dir[192];
    int slash = -1, i, index = -1;
    uint16_t saved = current_dir;

    hc_index = -1;
    if (!path || !path[0])
        return -1;
    for (i = 0; path[i]; i++)
        if (path[i] == '/') slash = i;
    if (slash >= (int)sizeof(dir) - 1)
        return -1;
    if (slash >= 0)
    {
        int parent;
        for (i = 0; i < (slash ? slash : 1); i++) dir[i] = path[i];
        dir[i] = '\0';
        parent = fs_resolve_dir_path(dir);
        if (parent < 0)
            return -1;
        current_dir = (uint16_t)parent;
    }
    index = fs_find(path + slash + 1);
    current_dir = saved;
    if (index < 0 || directory[index].type != FS_TYPE_FILE)
        return -1;
    hc_index = index;
    return (int)directory[index].size;
}

int vm_hc_read(int unused, unsigned int offset, unsigned char* buf, unsigned int len)
{
    (void)unused;
    if (hc_index < 0)
        return 0;
    return fs_file_read(hc_index, offset, buf, len);
}
