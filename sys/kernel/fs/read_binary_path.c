#include "nwos_internal.h"

typedef struct {
    int ram_mode;
    int drive;
    unsigned int part_lba;
    fs_sb_t sb;
    int sb_ok;
    int sb_committed;
    uint16_t dir;
    int view;
} read_path_context_t;

static void read_path_save(read_path_context_t* ctx)
{
    ctx->ram_mode = fs_ram_mode;
    ctx->drive = fs_current_drive;
    ctx->part_lba = fs_part_lba;
    ctx->sb = fs_sb;
    ctx->sb_ok = fs_sb_ok;
    ctx->sb_committed = fs_sb_committed;
    ctx->dir = current_dir;
    ctx->view = fs_view_root;
}

static void read_path_restore(const read_path_context_t* ctx)
{
    fs_ram_mode = ctx->ram_mode;
    fs_current_drive = ctx->drive;
    fs_part_lba = ctx->part_lba;
    fs_sb = ctx->sb;
    fs_sb_ok = ctx->sb_ok;
    fs_sb_committed = ctx->sb_committed;
    current_dir = ctx->dir;
    fs_view_root = ctx->view;
    fs_fat_invalidate();
}

static int read_path_drive(const char** path)
{
    const char* p = *path;
    int drive = -1;

    if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':')
    {
        char letter = p[0];

        if (letter >= 'a' && letter <= 'z')
            letter = (char)(letter - 'a' + 'A');

        drive = fs_drive_index_by_letter(letter);
        p += 2;
        if (p[0] == '/') p++;
    }

    *path = p;
    return drive;
}

int fs_read_binary_path(const char* path, unsigned char* buffer,
                        unsigned int max_size, unsigned int* out_size)
{
    read_path_context_t saved;
    char full[256];
    char dir_path[128];
    char leaf[MAX_FILENAME];
    const char* p = path;
    int drive;
    int len = 0;
    int parent;
    int index = -1;
    unsigned int size;
    unsigned int copy;
    int result = 0;

    if (out_size) *out_size = 0;
    if (path == 0 || buffer == 0 || max_size == 0) return 0;

    drive = read_path_drive(&p);

    full[0] = '/';
    len = 1;

    if (p[0] != '/')
    {
        const char* cwd = (drive < 0) ? fs_current_path() : "/";
        while (*cwd && len < (int)sizeof(full) - 1)
        {
            if (*cwd == '/' && len > 1 && full[len - 1] == '/') { cwd++; continue; }
            full[len++] = *cwd++;
        }
        if (len > 1 && full[len - 1] != '/' && len < (int)sizeof(full) - 1)
            full[len++] = '/';
    }

    while (*p && len < (int)sizeof(full) - 1)
        full[len++] = *p++;

    full[len] = '\0';

    if (!fs_split_file_path(full, dir_path, (int)sizeof(dir_path), leaf)) return 0;

    read_path_save(&saved);

    if (drive >= 0)
        fs_view_root = 0;

    if (!fs_ram_mode)
    {
        unsigned int base;

        if (drive < 0) drive = fs_current_drive;
        if (drive < 0 || drive >= ata_drive_count()) goto done;

        base = fs_drive_fs_base(drive);
        if (base == 0xFFFFFFFFu) goto done;

        if (drive != fs_current_drive)
        {
            fs_current_drive = drive;
            fs_part_lba = base;
            current_dir = 0;
            fs_load();
        }
        else
        {
            fs_part_lba = base;
        }
    }

    current_dir = 0;
    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0) goto done;

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used &&
            directory[i].type == FS_TYPE_FILE &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, leaf) == 0)
        {
            index = i;
            break;
        }
    }

    if (index < 0) goto done;

    size = directory[index].size;
    copy = size < max_size ? size : max_size;
    if (copy == 0) result = 1;
    else result = fs_file_read(index, 0, buffer, copy);
    if (result && out_size) *out_size = copy;

done:
    read_path_restore(&saved);
    return result;
}

unsigned int fs_get_file_size_path(const char* path)
{
    read_path_context_t saved;
    char full[256];
    char dir_path[128];
    char leaf[MAX_FILENAME];
    const char* p = path;
    int drive;
    int len = 0;
    int parent;
    int index = -1;
    unsigned int size = 0;

    if (path == 0 || path[0] == '\0') return 0;

    drive = read_path_drive(&p);

    full[0] = '/';
    len = 1;

    if (p[0] != '/')
    {
        const char* cwd = (drive < 0) ? fs_current_path() : "/";
        while (*cwd && len < (int)sizeof(full) - 1)
        {
            if (*cwd == '/' && len > 1 && full[len - 1] == '/') { cwd++; continue; }
            full[len++] = *cwd++;
        }
        if (len > 1 && full[len - 1] != '/' && len < (int)sizeof(full) - 1)
            full[len++] = '/';
    }

    while (*p && len < (int)sizeof(full) - 1)
        full[len++] = *p++;

    full[len] = '\0';

    if (!fs_split_file_path(full, dir_path, (int)sizeof(dir_path), leaf)) return 0;

    read_path_save(&saved);

    if (drive >= 0)
        fs_view_root = 0;

    if (!fs_ram_mode)
    {
        unsigned int base;

        if (drive < 0) drive = fs_current_drive;
        if (drive < 0 || drive >= ata_drive_count()) goto done;

        base = fs_drive_fs_base(drive);
        if (base == 0xFFFFFFFFu) goto done;

        if (drive != fs_current_drive)
        {
            fs_current_drive = drive;
            fs_part_lba = base;
            current_dir = 0;
            fs_load();
        }
        else
        {
            fs_part_lba = base;
        }
    }

    current_dir = 0;
    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0) goto done;

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used &&
            directory[i].type == FS_TYPE_FILE &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, leaf) == 0)
        {
            index = i;
            break;
        }
    }

    if (index < 0) goto done;

    size = directory[index].size;

done:
    read_path_restore(&saved);
    return size;
}
