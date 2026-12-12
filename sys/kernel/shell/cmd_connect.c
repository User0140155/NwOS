#include "nwos_internal.h"

/*
 * connect -iso <file.iso>
 *
 * The ISO9660 image is imported into /cdrom/<image-name>/ so the normal
 * `ls`, `cd`, `cat`, `run` and editor commands can browse its contents.
 * The connected media are also listed by `disks`.
 */

#define CDROM_MAX_MEDIA  8
#define CDROM_DEPTH      16
#define CDROM_PATH_MAX   256
#define CDROM_IO_CHUNK   2048u

typedef struct
{
    int used;
    char name[MAX_FILENAME];
    char source[CDROM_PATH_MAX];
    unsigned long long bytes;
    int files;
    int dirs;
    int mount_dir;
} cdrom_media_t;

static cdrom_media_t cdrom_media[CDROM_MAX_MEDIA];
static int cdrom_container_slot = -1;

static int connect_slash(int c)
{
    return c == '/' || c == '\\';
}

static void connect_copy(char* dst, const char* src, int cap)
{
    int i = 0;

    if (!dst || cap <= 0) return;

    if (src)
    {
        while (src[i] && i < cap - 1)
        {
            dst[i] = src[i];
            i++;
        }
    }

    dst[i] = '\0';
}

static int connect_ci_equal(const char* a, const char* b)
{
    while (*a && *b)
    {
        char ca = *a;
        char cb = *b;

        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');

        if (ca != cb) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void connect_sanitize(const char* raw, char out[MAX_FILENAME])
{
    int n = 0;

    if (!raw) raw = "";

    while (*raw && n < MAX_FILENAME - 1)
    {
        unsigned char c = (unsigned char)*raw++;

        if (c <= 0x20 || c == 0x7F || c == '/' || c == '\\' ||
            c == ':' || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|')
        {
            c = '_';
        }

        out[n++] = (char)c;
    }

    if (n == 0)
    {
        connect_copy(out, "item", MAX_FILENAME);
        return;
    }

    out[n] = '\0';

    if (strcmp(out, ".") == 0 || strcmp(out, "..") == 0)
        connect_copy(out, "item", MAX_FILENAME);
}

static int connect_name_in_use(int parent, const char* name)
{
    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static void connect_uint_text(unsigned int value, char* out, int cap)
{
    char digits[12];
    int n = 0;
    int pos = 0;

    if (value == 0)
    {
        if (cap > 0) out[pos++] = '0';
        if (cap > pos) out[pos] = '\0';
        return;
    }

    while (value > 0 && n < (int)sizeof(digits))
    {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }

    while (n > 0 && pos < cap - 1)
        out[pos++] = digits[--n];

    out[pos] = '\0';
}

static void connect_unique_name(int parent, const char* raw,
                                char out[MAX_FILENAME])
{
    char base[MAX_FILENAME];

    connect_sanitize(raw, base);

    if (!connect_name_in_use(parent, base))
    {
        connect_copy(out, base, MAX_FILENAME);
        return;
    }

    for (unsigned int attempt = 1; attempt < 10000; attempt++)
    {
        char suffix[12];
        char candidate[MAX_FILENAME];
        int slen;
        int blen;

        suffix[0] = '~';
        connect_uint_text(attempt, suffix + 1, (int)sizeof(suffix) - 1);
        slen = 0;
        while (suffix[slen]) slen++;

        blen = 0;
        while (base[blen]) blen++;

        if (blen + slen > MAX_FILENAME - 1)
            blen = MAX_FILENAME - 1 - slen;

        if (blen < 0) blen = 0;

        for (int i = 0; i < blen; i++) candidate[i] = base[i];
        for (int i = 0; i < slen; i++) candidate[blen + i] = suffix[i];
        candidate[blen + slen] = '\0';

        if (!connect_name_in_use(parent, candidate))
        {
            connect_copy(out, candidate, MAX_FILENAME);
            return;
        }
    }

    connect_copy(out, "item", MAX_FILENAME);
}

static int connect_create_dir(int parent, const char* name)
{
    int slot = fs_dir_alloc_slot();

    if (slot < 0)
        return -1;

    fs_entry_clear(slot);
    directory[slot].used = 1;
    directory[slot].type = FS_TYPE_DIR;
    directory[slot].parent = (uint16_t)parent;
    directory[slot].size = 0;
    connect_copy(directory[slot].name, name, MAX_FILENAME);

    return slot;
}

static int connect_create_file(int parent, const char* name, unsigned int size)
{
    int slot = fs_dir_alloc_slot();

    if (slot < 0)
        return -1;

    fs_entry_clear(slot);
    directory[slot].used = 1;
    directory[slot].type = FS_TYPE_FILE;
    directory[slot].parent = (uint16_t)parent;
    directory[slot].size = 0;
    connect_copy(directory[slot].name, name, MAX_FILENAME);

    if (size != 0 && !fs_file_resize(slot, size))
    {
        fs_entry_clear(slot);
        return -1;
    }

    return slot;
}

static void connect_remove_tree(int index)
{
    if (index <= 0 || index >= fs_dir_cap)
        return;

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used && directory[i].parent == (uint16_t)index)
            connect_remove_tree(i);
    }

    if (directory[index].type == FS_TYPE_FILE)
        fs_file_release(index);

    fs_entry_clear(index);
}

static int connect_ensure_child_dir(int parent, const char* name)
{
    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (directory[i].used &&
            directory[i].type == FS_TYPE_DIR &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, name) == 0)
            return i;
    }

    return connect_create_dir(parent, name);
}

static int connect_find_media(const char* source)
{
    for (int i = 0; i < CDROM_MAX_MEDIA; i++)
    {
        if (cdrom_media[i].used && strcmp(cdrom_media[i].source, source) == 0)
            return i;
    }
    return -1;
}

int cdrom_container_dir(void)
{
    /* The container is persisted in the directory table across reboots, so
     * recover its slot the first time it is needed instead of relying on the
     * in-memory connect state. */
    if (cdrom_container_slot < 0)
    {
        for (int i = 1; i < fs_dir_cap; i++)
        {
            if (directory[i].used &&
                directory[i].type == FS_TYPE_DIR &&
                directory[i].parent == 0 &&
                strcmp(directory[i].name, "cdrom") == 0)
            {
                cdrom_container_slot = i;
                break;
            }
        }
    }

    return cdrom_container_slot;
}

int cdrom_media_slot_for_root(int root)
{
    for (int i = 0; i < CDROM_MAX_MEDIA; i++)
    {
        if (cdrom_media[i].used && cdrom_media[i].mount_dir == root)
            return i;
    }
    return -1;
}

int cdrom_media_root_slot(int slot)
{
    if (slot < 0 || slot >= CDROM_MAX_MEDIA || !cdrom_media[slot].used)
        return -1;

    if (cdrom_media[slot].mount_dir <= 0 ||
        cdrom_media[slot].mount_dir >= fs_dir_cap ||
        !directory[cdrom_media[slot].mount_dir].used)
        return -1;

    return cdrom_media[slot].mount_dir;
}

const char* cdrom_media_source(int slot)
{
    if (slot < 0 || slot >= CDROM_MAX_MEDIA || !cdrom_media[slot].used)
        return "";

    return cdrom_media[slot].source;
}

const char* cdrom_media_label(int slot)
{
    static char label[16];
    int n = 0;

    if (slot < 0 || slot >= CDROM_MAX_MEDIA || !cdrom_media[slot].used)
        return "";

    label[n++] = 'c';
    label[n++] = 'd';
    label[n++] = 'r';
    label[n++] = 'o';
    label[n++] = 'm';
    if (slot >= 10)
        label[n++] = (char)('0' + (slot / 10) % 10);
    label[n++] = (char)('0' + (slot % 10));
    label[n] = '\0';
    return label;
}

int cdrom_media_root_by_label(const char* label)
{
    int slot = -1;
    int digits = 0;
    int value = 0;
    const char* p = label;

    if (p == 0)
        return -1;

    if (p[0] == '/')
        p++;

    if (p[0] != 'c' || p[1] != 'd' || p[2] != 'r' ||
        p[3] != 'o' || p[4] != 'm')
        return -1;

    p += 5;

    while (*p >= '0' && *p <= '9')
    {
        int next = value * 10 + (*p - '0');

        if (next < value)
            return -1;

        value = next;
        digits++;
        p++;
    }

    if (digits == 0)
        value = 0;

    while (*p == '/' || *p == ' ')
        p++;

    if (*p != '\0')
        return -1;

    if (value < 0 || value >= CDROM_MAX_MEDIA)
        return -1;

    slot = value;

    if (!cdrom_media[slot].used)
        return -1;

    if (cdrom_media[slot].mount_dir <= 0 ||
        cdrom_media[slot].mount_dir >= fs_dir_cap ||
        !directory[cdrom_media[slot].mount_dir].used)
        return -1;

    return cdrom_media[slot].mount_dir;
}

typedef struct
{
    iso9660_volume_t* vol;
    unsigned long long bytes;
    int files;
    int dirs;
    int depth;
    int failed;
} connect_scan_t;

static int connect_scan_cb(void* vctx, const iso9660_entry_t* entry)
{
    connect_scan_t* ctx = (connect_scan_t*)vctx;

    if (!ctx || !entry)
        return 1;

    if (entry->is_dir)
    {
        ctx->dirs++;

        if (ctx->depth < CDROM_DEPTH)
        {
            connect_scan_t sub;
            sub.vol = ctx->vol;
            sub.bytes = 0;
            sub.files = 0;
            sub.dirs = 0;
            sub.depth = ctx->depth + 1;
            sub.failed = 0;

            if (!iso9660_walk_dir(ctx->vol, entry->lba, entry->size,
                                  connect_scan_cb, &sub))
                ctx->failed = 1;

            ctx->bytes += sub.bytes;
            ctx->files += sub.files;
            ctx->dirs += sub.dirs;

            if (sub.failed)
                ctx->failed = 1;
        }
    }
    else
    {
        ctx->files++;
        ctx->bytes += entry->size;
    }

    return ctx->failed ? 1 : 0;
}

typedef struct
{
    iso9660_volume_t* vol;
    int parent;
    int depth;
    int failed;
    unsigned long long copied;
} connect_import_t;

static int connect_import_file(iso9660_volume_t* vol,
                               const iso9660_entry_t* entry,
                               int parent, const char* name)
{
    unsigned char buffer[CDROM_IO_CHUNK];
    int slot = connect_create_file(parent, name, entry->size);
    unsigned int offset = 0;

    if (slot < 0)
        return 0;

    while (offset < entry->size)
    {
        unsigned int chunk = entry->size - offset;

        if (chunk > CDROM_IO_CHUNK)
            chunk = CDROM_IO_CHUNK;

        if (!iso9660_read_data(vol, entry->lba, offset, buffer, chunk) ||
            !fs_file_write_at(slot, offset, buffer, chunk))
        {
            fs_file_release(slot);
            fs_entry_clear(slot);
            return 0;
        }

        offset += chunk;
    }

    return 1;
}

static int connect_import_cb(void* vctx, const iso9660_entry_t* entry)
{
    connect_import_t* ctx = (connect_import_t*)vctx;
    char name[MAX_FILENAME];

    if (!ctx || !entry)
        return 1;

    connect_unique_name(ctx->parent, entry->name, name);

    if (entry->is_dir)
    {
        int slot = connect_create_dir(ctx->parent, name);

        if (slot < 0)
        {
            ctx->failed = 1;
            return 1;
        }

        if (ctx->depth < CDROM_DEPTH)
        {
            connect_import_t sub;
            sub.vol = ctx->vol;
            sub.parent = slot;
            sub.depth = ctx->depth + 1;
            sub.failed = 0;
            sub.copied = 0;

            iso9660_walk_dir(ctx->vol, entry->lba, entry->size,
                             connect_import_cb, &sub);

            if (sub.failed)
                ctx->failed = 1;
        }
    }
    else
    {
        if (!connect_import_file(ctx->vol, entry, ctx->parent, name))
            ctx->failed = 1;
        else
            ctx->copied += entry->size;
    }

    return ctx->failed ? 1 : 0;
}

static void connect_media_name(const char* path, char out[MAX_FILENAME])
{
    const char* base = path;
    int length;
    int keep;

    for (const char* p = path; *p; p++)
    {
        if (connect_slash((unsigned char)*p))
            base = p + 1;
    }

    length = 0;
    while (base[length])
        length++;

    keep = length;

    if (keep > 4 && base[keep - 4] == '.' &&
        (base[keep - 3] == 'i' || base[keep - 3] == 'I') &&
        (base[keep - 2] == 's' || base[keep - 2] == 'S') &&
        (base[keep - 1] == 'o' || base[keep - 1] == 'O'))
    {
        keep -= 4;
    }
    else if (keep > 4 && base[keep - 4] == '.' &&
             (base[keep - 3] == 'i' || base[keep - 3] == 'I') &&
             (base[keep - 2] == 'm' || base[keep - 2] == 'M') &&
             (base[keep - 1] == 'g' || base[keep - 1] == 'G'))
    {
        keep -= 4;
    }

    {
        char temp[MAX_FILENAME];
        int n = keep < MAX_FILENAME - 1 ? keep : MAX_FILENAME - 1;

        for (int i = 0; i < n; i++) temp[i] = base[i];
        temp[n] = '\0';

        connect_sanitize(temp, out);
    }
}

static void connect_usage(void)
{
    print("Usage: connect -iso <file.iso>\n");
    print("  Imports the ISO9660 image as a separate disk view.\n");
    print("  Connected media are listed by 'disks' and 'watch -disk'.\n");
    print("  Browse one with: watch -disk cdrom0/\n");
}

int cdrom_media_count(void)
{
    int n = 0;

    for (int i = 0; i < CDROM_MAX_MEDIA; i++)
        if (cdrom_media[i].used) n++;

    return n;
}

void cdrom_list_media(void)
{
    int any = 0;

    for (int i = 0; i < CDROM_MAX_MEDIA; i++)
    {
        if (!cdrom_media[i].used)
            continue;

        if (!any)
        {
            print_title("\n=== CD-ROM MEDIA ===\n\n");
            any = 1;
        }

        set_color(TERM_COLOR_LIGHT_CYAN);
        print("  cdrom");
        print_int(i);
        set_color(base_color);
        print("  ");
        print(cdrom_media[i].name);
        print("  ");
        print_size_human(cdrom_media[i].bytes);
        print("  ");
        print_int(cdrom_media[i].files);
        print(" file(s)\n");
        print("           source: ");
        print(cdrom_media[i].source);
        print("\n           view:   ");
        print(cdrom_media_label(i));
        print("/  (watch -disk ");
        print(cdrom_media_label(i));
        print("/)");
        putchar_os('\n');
    }

    if (any)
        putchar_os('\n');
}

void cmd_connect(const char* args)
{
    char path[CDROM_PATH_MAX];
    char media_name[MAX_FILENAME];
    char mount_name[MAX_FILENAME];
    iso9660_volume_t vol;
    connect_scan_t scan;
    connect_import_t import;
    fs_usage_t usage;
    int media_slot;
    int cdrom_dir;
    int mount_dir;
    int length = 0;
    const char* p;

    if (!args)
        args = "";

    p = args;

    while (*p == ' ' || *p == '\t') p++;

    if (strncmp(p, "-iso", 4) != 0 ||
        (p[4] != ' ' && p[4] != '\t' && p[4] != '\0'))
    {
        connect_usage();
        return;
    }

    p += 4;

    while (*p == ' ' || *p == '\t') p++;

    while (*p && *p != ' ' && *p != '\t')
    {
        if (length < CDROM_PATH_MAX - 1)
            path[length++] = *p;
        p++;
    }
    path[length] = '\0';

    if (length == 0)
    {
        connect_usage();
        return;
    }

    if (!iso9660_open(path, &vol))
    {
        print_error("connect: not an ISO9660 image: ");
        print_error(path);
        putchar_os('\n');
        return;
    }

    scan.vol = &vol;
    scan.bytes = 0;
    scan.files = 0;
    scan.dirs = 0;
    scan.depth = 0;
    scan.failed = 0;

    if (!iso9660_walk_dir(&vol, vol.root_lba, vol.root_size,
                          connect_scan_cb, &scan) || scan.failed)
    {
        print_error("connect: cannot read the ISO directory tree.\n");
        return;
    }

    if (!fs_usage_current(&usage))
    {
        print_error("connect: filesystem is not ready.\n");
        return;
    }

    if (scan.bytes > usage.free_bytes)
    {
        print_error("connect: not enough free space to import the image.\n");
        print("  image content: ");
        print_size_human(scan.bytes);
        print("\n  free:          ");
        print_size_human(usage.free_bytes);
        putchar_os('\n');
        return;
    }

    media_slot = connect_find_media(path);

    connect_media_name(path, media_name);

    cdrom_dir = connect_ensure_child_dir(0, "cdrom");

    if (cdrom_dir < 0)
    {
        print_error("connect: cannot create /cdrom.\n");
        return;
    }

    cdrom_container_slot = cdrom_dir;

    if (media_slot >= 0 && cdrom_media[media_slot].used)
    {
        mount_dir = cdrom_media[media_slot].mount_dir;

        if (mount_dir <= 0 || mount_dir >= fs_dir_cap ||
            !directory[mount_dir].used)
        {
            connect_unique_name(cdrom_dir, media_name, mount_name);
            mount_dir = connect_create_dir(cdrom_dir, mount_name);
        }
        else
        {
            connect_copy(mount_name, directory[mount_dir].name, MAX_FILENAME);
            connect_remove_tree(mount_dir);
            mount_dir = connect_create_dir(cdrom_dir, mount_name);
        }
    }
    else
    {
        connect_unique_name(cdrom_dir, media_name, mount_name);
        mount_dir = connect_create_dir(cdrom_dir, mount_name);
    }

    if (mount_dir < 0)
    {
        print_error("connect: cannot create the mount directory.\n");
        return;
    }

    import.vol = &vol;
    import.parent = mount_dir;
    import.depth = 0;
    import.failed = 0;
    import.copied = 0;

    print("connect: importing ");
    print_size_human(scan.bytes);
    print(" from ");
    print(path);
    print(" ...\n");

    iso9660_walk_dir(&vol, vol.root_lba, vol.root_size,
                     connect_import_cb, &import);

    if (import.failed)
    {
        print_error("connect: import failed; the partial tree was removed.\n");
        connect_remove_tree(mount_dir);
        fs_save_directory();
        return;
    }

    fs_save_directory();

    if (media_slot < 0)
    {
        media_slot = -1;

        for (int i = 0; i < CDROM_MAX_MEDIA; i++)
        {
            if (!cdrom_media[i].used)
            {
                media_slot = i;
                break;
            }
        }
    }

    if (media_slot >= 0)
    {
        cdrom_media_t* media = &cdrom_media[media_slot];

        media->used = 1;
        connect_copy(media->name, mount_name, MAX_FILENAME);
        connect_copy(media->source, path, CDROM_PATH_MAX);
        media->bytes = scan.bytes;
        media->files = scan.files;
        media->dirs = scan.dirs;
        media->mount_dir = mount_dir;
    }

    if (media_slot >= 0)
    {
        fs_view_root = mount_dir;
        current_dir = (uint16_t)mount_dir;
    }

    print_success("connect: ISO mounted as view ");
    if (media_slot >= 0)
    {
        print(cdrom_media_label(media_slot));
        print(":/");
    }
    else
    {
        print(mount_name);
    }
    putchar_os('\n');

    print("  ");
    print_int(scan.files);
    print(" file(s), ");
    print_int(scan.dirs);
    print(" directorie(s), ");
    print_size_human(scan.bytes);
    putchar_os('\n');
    print("  Browse with: watch -disk cdrom0/\n");
    print("  Leave with:  watch -disk ");
    putchar_os(fs_get_drive_letter());
    print(":/\n");
}
