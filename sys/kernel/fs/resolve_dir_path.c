#include "nwos_internal.h"

uint16_t fs_removed[FS_REMOVED_MAX];
int fs_removed_count = 0;

int fs_entry_hidden(int index)
{
    if (index <= 0)
        return 0;

    if (fs_view_root == 0 && index == cdrom_container_dir())
        return 1;

    return 0;
}

int fs_resolve_dir_path(const char* path)
{
    if (path == 0 || path[0] == '\0')
        return -1;

    int root = fs_view_root;
    int dir = (path[0] == '/') ? root : current_dir;
    const char* p = path;

    while (*p)
    {
        while (*p == '/')
            p++;

        if (*p == '\0')
            break;

        char part[MAX_FILENAME];
        int len = 0;

        while (*p && *p != '/')
        {
            if (len >= MAX_FILENAME - 1)
                return -1;

            part[len++] = *p++;
        }

        part[len] = '\0';

        if (strcmp(part, ".") == 0)
            continue;

        if (strcmp(part, "..") == 0)
        {
            if (dir != root && dir != 0)
                dir = directory[dir].parent;

            continue;
        }

        int found = -1;

        for (int i = 1; i < fs_dir_cap; i++)
        {
            if (directory[i].used &&
                directory[i].type == FS_TYPE_DIR &&
                directory[i].parent == (uint16_t)dir &&
                strcmp(directory[i].name, part) == 0)
            {
                found = i;
                break;
            }
        }

        if (found == -1 || fs_entry_hidden(found))
            return -1;

        dir = found;
    }

    return dir;
}

unsigned int fs_get_file_size(const char* name)
{
    int index = fs_find(name);

    if (index == -1)
        return 0;

    return directory[index].size;
}

void fs_entry_release(int index)
{
    if (index < 0 || index >= fs_dir_cap)
        return;

    if (directory[index].type == FS_TYPE_FILE)
        fs_file_release(index);

    fs_entry_clear(index);
}

void fs_entry_release_tree(int index, int depth)
{
    if (depth > 32) return;

    for (int i = 0; i < fs_dir_cap; i++)
    {
        if (i != index && directory[i].used &&
            directory[i].parent == index)
        {
            fs_entry_release_tree(i, depth + 1);
        }
    }

    fs_entry_release(index);
}

void fs_release_finish(uint16_t fallback)
{
    if (current_dir >= fs_dir_cap || !directory[current_dir].used)
        current_dir = fallback;
}
