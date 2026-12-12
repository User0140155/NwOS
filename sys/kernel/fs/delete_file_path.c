#include "nwos_internal.h"

int fs_path_is_file(const char* path)
{
    char dir_path[256];
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int index;

    if (!fs_split_file_path(path, dir_path, sizeof(dir_path), leaf))
        return 0;

    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0)
        return 0;

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    index = fs_find(leaf);
    current_dir = saved_dir;

    return index >= 0 && directory[index].type == FS_TYPE_FILE;
}

int fs_write_binary_path(const char* path, const unsigned char* data,
                         unsigned int size)
{
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int result;

    if (path == 0)
        return 0;

    parent = fs_prepare_rootfs_path(path, leaf);
    if (parent < 0)
        return 0;

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    result = fs_write_binary(leaf, data, size);
    current_dir = saved_dir;

    return result;
}

int fs_delete_file_path(const char* path)
{
    char dir_path[256];
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int index;

    if (!fs_split_file_path(path, dir_path, sizeof(dir_path), leaf))
        return 0;

    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0)
        return 0;

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    index = fs_find(leaf);

    if (index < 0 || directory[index].type != FS_TYPE_FILE)
    {
        current_dir = saved_dir;
        return 0;
    }

    fs_file_release(index);
    fs_entry_clear(index);
    fs_save_directory();
    current_dir = saved_dir;

    return 1;
}

int fs_run_nwo_path(const char* path)
{
    return fs_run_nwo_path_args(path, 0, 0);
}

int fs_run_nwo_path_args(const char* path, int argc,
                         const char* const* argv)
{
    char dir_path[256];
    char leaf[MAX_FILENAME];
    char absolute[256];
    uint16_t saved_dir;
    int parent;
    int index;
    int length;

    if (!fs_split_file_path(path, dir_path, sizeof(dir_path), leaf))
        return 0;

    saved_dir = current_dir;

    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0)
        return 0;

    current_dir = (uint16_t)parent;
    index = fs_find(leaf);

    if (index < 0 || directory[index].type != FS_TYPE_FILE)
    {
        current_dir = saved_dir;
        return 0;
    }

    /* Build an absolute path so the program can be loaded after the caller's
     * working directory has been restored. Native programs expect to inherit
     * the shell's current directory, not the directory of their executable. */
    const char* parent_path = fs_current_path();

    length = 0;
    while (parent_path[length] != '\0' && length < (int)sizeof(absolute) - 1)
    {
        absolute[length] = parent_path[length];
        length++;
    }

    if (length == 0 || absolute[length - 1] != '/')
    {
        if (length < (int)sizeof(absolute) - 1)
            absolute[length++] = '/';
    }

    for (int i = 0; leaf[i] != '\0' && length < (int)sizeof(absolute) - 1; i++)
        absolute[length++] = leaf[i];

    absolute[length] = '\0';

    current_dir = saved_dir;

    nwo_run_argv(absolute, argc, argv);
    current_dir = saved_dir;

    return 1;
}
