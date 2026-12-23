#include "nwos_internal.h"

/* mv/cp for files and directory trees, with absolute or relative paths. */

#define MVCP_MAX_FILE_SIZE (4u * 1024u * 1024u)

static int mvcp_token(const char** p, char* dst, int cap)
{
    int n = 0;

    while (**p == ' ' || **p == '\t') (*p)++;
    while (**p && **p != ' ' && **p != '\t' && **p != '"' && n < cap - 1)
        dst[n++] = *(*p)++;
    dst[n] = '\0';
    return n;
}

static int mvcp_find_child(int parent, const char* name)
{
    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used && !fs_entry_hidden(i) &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, name) == 0)
            return i;
    }
    return -1;
}

/* Resolve a path to an existing file or directory entry. */
static int mvcp_resolve_entry(const char* path, char leaf[MAX_FILENAME],
                              int* parent_out)
{
    char dir_path[256];
    int parent;
    int len = 0;
    const char* slash = 0;

    if (!path || !path[0]) return -1;
    while (path[len])
    {
        if (path[len] == '/') slash = path + len;
        len++;
    }
    if (len >= 256) return -1;

    const char* leaf_src = slash ? slash + 1 : path;
    int leaf_len = 0;
    while (leaf_src[leaf_len])
    {
        if (leaf_len >= MAX_FILENAME - 1) return -1;
        leaf[leaf_len] = leaf_src[leaf_len];
        leaf_len++;
    }
    leaf[leaf_len] = '\0';
    if (leaf_len == 0) return -1;

    if (!slash)
        parent = current_dir;
    else
    {
        int n = (int)(slash - path);
        if (n == 0) parent = fs_view_root;
        else
        {
            if (n >= (int)sizeof(dir_path)) return -1;
            for (int i = 0; i < n; i++) dir_path[i] = path[i];
            dir_path[n] = '\0';
            parent = fs_resolve_dir_path(dir_path);
        }
    }

    if (parent < 0 || parent >= fs_dir_cap || !directory[parent].used ||
        directory[parent].type != FS_TYPE_DIR)
        return -1;

    if (parent_out) *parent_out = parent;
    return mvcp_find_child(parent, leaf);
}

/* Build the absolute path of the current directory. */
static int mvcp_current_dir_path(char* out, int cap)
{
    char parts[32][MAX_FILENAME];
    int depth = 0;
    int dir = current_dir;
    int pos = 0;

    while (dir > 0 && dir < fs_dir_cap && directory[dir].used &&
           depth < 32)
    {
        const char* name = directory[dir].name;
        int n = 0;
        while (name[n] && n < MAX_FILENAME) n++;
        for (int i = 0; i < n; i++) parts[depth][i] = name[i];
        parts[depth][n] = '\0';
        depth++;
        dir = directory[dir].parent;
    }

    if (depth >= 32) return 0;

    if (pos >= cap - 1) return 0;
    out[pos++] = '/';
    for (int i = depth - 1; i >= 0; i--)
    {
        for (int j = 0; parts[i][j]; j++)
        {
            if (pos >= cap - 1) return 0;
            out[pos++] = parts[i][j];
        }
        if (i > 0)
        {
            if (pos >= cap - 1) return 0;
            out[pos++] = '/';
        }
    }
    out[pos] = '\0';
    return 1;
}

/* Resolve the parent directory of a destination path, creating directories
 * as needed, and return the destination leaf name. */
static int mvcp_ensure_dest_parent(const char* path, char leaf[MAX_FILENAME])
{
    char abs[320];

    if (!path || !path[0]) return -1;

    if (path[0] == '/')
    {
        int n = 0;
        while (path[n] && n < (int)sizeof(abs) - 1) { abs[n] = path[n]; n++; }
        abs[n] = '\0';
    }
    else
    {
        char cwd[256];
        int n = 0;
        if (!mvcp_current_dir_path(cwd, sizeof(cwd))) return -1;
        while (cwd[n] && n < (int)sizeof(abs) - 80) { abs[n] = cwd[n]; n++; }
        if (n > 0 && abs[n - 1] != '/') abs[n++] = '/';
        int i = 0;
        while (path[i] && n < (int)sizeof(abs) - 1) abs[n++] = path[i++];
        abs[n] = '\0';
    }

    return fs_prepare_rootfs_path(abs, leaf);
}

/* 1 if candidate is inside (or equal to) dir_index. */
static int mvcp_is_descendant(int candidate, int dir_index, int depth)
{
    if (depth > 32) return 0;
    while (candidate > 0 && candidate < fs_dir_cap && directory[candidate].used)
    {
        if (candidate == dir_index) return 1;
        candidate = directory[candidate].parent;
    }
    return 0;
}

static int mvcp_copy_file_data(int src, int dst)
{
    unsigned int size = directory[src].size;
    unsigned char* buf;
    int ok = 0;

    if (size == 0)
    {
        directory[dst].size = 0;
        directory[dst].first = 0;
        return 1;
    }
    if (size > MVCP_MAX_FILE_SIZE)
        return 0;

    buf = (unsigned char*)fs_mem_alloc(size);
    if (!buf) return 0;

    if (fs_file_read(src, 0, buf, size))
        ok = fs_file_write(dst, buf, size);

    fs_mem_free(buf, size);
    return ok;
}

static int mvcp_copy_tree(int src_dir, int dst_dir, int depth)
{
    int initial_cap;

    if (depth > 24) return 0;

    initial_cap = fs_dir_cap;
    for (int i = 1; i < initial_cap; i++)
    {
        if (!directory[i].used || directory[i].parent != (uint16_t)src_dir)
            continue;

        int slot = fs_dir_alloc_slot();
        if (slot < 0) return 0;

        fs_entry_clear(slot);
        directory[slot].used = 1;
        directory[slot].type = directory[i].type;
        directory[slot].parent = (uint16_t)dst_dir;
        directory[slot].size = 0;
        directory[slot].first = 0;
        for (int c = 0; c < MAX_FILENAME; c++)
            directory[slot].name[c] = directory[i].name[c];

        if (directory[i].type == FS_TYPE_FILE)
        {
            if (!mvcp_copy_file_data(i, slot))
                return 0;
        }
        else if (!mvcp_copy_tree(i, slot, depth + 1))
            return 0;
    }
    return 1;
}

void cmd_mv(const char* args)
{
    char src_path[256], dst_path[256];
    char src_leaf[MAX_FILENAME], dst_leaf[MAX_FILENAME];
    const char* p = args ? args : "";
    int src_parent = -1, dst_parent = -1;
    int src, dst;
    uint16_t saved_dir;

    if (!mvcp_token(&p, src_path, sizeof(src_path)) ||
        !mvcp_token(&p, dst_path, sizeof(dst_path)))
    {
        print_error("Usage: mv <source> <destination>\n");
        script_command_failed = 1;
        return;
    }

    src = mvcp_resolve_entry(src_path, src_leaf, &src_parent);
    if (src < 0)
    {
        print_error("mv: source not found: ");
        print_error(src_path);
        putchar_os('\n');
        script_command_failed = 1;
        return;
    }

    /* If the destination names an existing directory, keep the source name. */
    dst = mvcp_resolve_entry(dst_path, dst_leaf, &dst_parent);
    if (dst >= 0 && directory[dst].type == FS_TYPE_DIR)
    {
        dst_parent = dst;
        for (int i = 0; i < MAX_FILENAME; i++) dst_leaf[i] = src_leaf[i];
        dst = mvcp_find_child(dst_parent, dst_leaf);
    }
    else if (dst >= 0)
    {
        /* Overwrite an existing file (refuse when a directory is involved). */
        if (directory[src].type == FS_TYPE_DIR ||
            directory[dst].type == FS_TYPE_DIR)
        {
            print_error("mv: destination exists and is not a file.\n");
            script_command_failed = 1;
            return;
        }
    }
    else
    {
        saved_dir = current_dir;
        dst_parent = mvcp_ensure_dest_parent(dst_path, dst_leaf);
        current_dir = saved_dir;
        if (dst_parent < 0)
        {
            print_error("mv: cannot create destination directory.\n");
            script_command_failed = 1;
            return;
        }
    }

    if (src_parent == dst_parent && strcmp(src_leaf, dst_leaf) == 0)
        return;

    if (directory[src].type == FS_TYPE_DIR &&
        mvcp_is_descendant(dst_parent, src, 0))
    {
        print_error("mv: cannot move a directory into itself.\n");
        script_command_failed = 1;
        return;
    }

    if (dst >= 0 && dst != src)
        fs_entry_release(dst);

    directory[src].parent = (uint16_t)dst_parent;
    for (int i = 0; i < MAX_FILENAME; i++)
        directory[src].name[i] = dst_leaf[i];
    fs_save_directory();

    print_success("Moved '");
    print_success(src_path);
    print_success("' to '");
    print_success(dst_path);
    print_success("'.\n");
}

void cmd_cp(const char* args)
{
    char src_path[256], dst_path[256];
    char src_leaf[MAX_FILENAME], dst_leaf[MAX_FILENAME];
    const char* p = args ? args : "";
    int src_parent = -1, dst_parent = -1;
    int src, dst;
    uint16_t saved_dir;
    int slot;
    int ok;

    if (!mvcp_token(&p, src_path, sizeof(src_path)) ||
        !mvcp_token(&p, dst_path, sizeof(dst_path)))
    {
        print_error("Usage: cp <source> <destination>\n");
        script_command_failed = 1;
        return;
    }

    src = mvcp_resolve_entry(src_path, src_leaf, &src_parent);
    if (src < 0)
    {
        print_error("cp: source not found: ");
        print_error(src_path);
        putchar_os('\n');
        script_command_failed = 1;
        return;
    }

    dst = mvcp_resolve_entry(dst_path, dst_leaf, &dst_parent);
    if (dst >= 0 && directory[dst].type == FS_TYPE_DIR)
    {
        dst_parent = dst;
        for (int i = 0; i < MAX_FILENAME; i++) dst_leaf[i] = src_leaf[i];
        dst = mvcp_find_child(dst_parent, dst_leaf);
    }
    else if (dst >= 0)
    {
        print_error("cp: destination already exists.\n");
        script_command_failed = 1;
        return;
    }
    else
    {
        saved_dir = current_dir;
        dst_parent = mvcp_ensure_dest_parent(dst_path, dst_leaf);
        current_dir = saved_dir;
        if (dst_parent < 0)
        {
            print_error("cp: cannot create destination directory.\n");
            script_command_failed = 1;
            return;
        }
    }

    if (directory[src].type == FS_TYPE_DIR &&
        mvcp_is_descendant(dst_parent, src, 0))
    {
        print_error("cp: cannot copy a directory into itself.\n");
        script_command_failed = 1;
        return;
    }

    if (dst >= 0)
    {
        print_error("cp: destination already exists.\n");
        script_command_failed = 1;
        return;
    }

    slot = fs_dir_alloc_slot();
    if (slot < 0)
    {
        print_error("cp: no free file slots.\n");
        script_command_failed = 1;
        return;
    }

    fs_entry_clear(slot);
    directory[slot].used = 1;
    directory[slot].type = directory[src].type;
    directory[slot].parent = (uint16_t)dst_parent;
    directory[slot].size = 0;
    directory[slot].first = 0;
    for (int i = 0; i < MAX_FILENAME; i++)
        directory[slot].name[i] = dst_leaf[i];

    ok = 1;
    if (directory[src].type == FS_TYPE_FILE)
        ok = mvcp_copy_file_data(src, slot);
    else
        ok = mvcp_copy_tree(src, slot, 0);

    if (!ok)
    {
        fs_entry_release_tree(slot, 0);
        print_error("cp: failed to copy '");
        print_error(src_path);
        print_error("'.\n");
        script_command_failed = 1;
        return;
    }

    fs_save_directory();
    print_success("Copied '");
    print_success(src_path);
    print_success("' to '");
    print_success(dst_path);
    print_success("'.\n");
}
