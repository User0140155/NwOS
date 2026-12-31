#include "recovery_internal.h"
#include "nwlz.h"

#define SB_VERSION     1u
#define SB_RAW_FLAG    0x80000000u
#define SB_ENTRY_BYTES 44u
#define SB_DIR         "backup"
#define SB_EXT         ".sysback"
#define SB_MAX_LIST    16

void fs_fat_link(unsigned int cluster, unsigned int next);
unsigned int fs_cluster_lba(unsigned int cluster);

static unsigned char block_raw[NWLZ_BLOCK];
static unsigned char block_packed[NWLZ_BLOCK];

typedef struct
{
    volume_t* vol;
    unsigned int first;
    unsigned int cluster;
    unsigned int sector;
    unsigned int fill;
    unsigned int total;
    int failed;
    unsigned char buf[512];
} writer_t;

typedef struct
{
    volume_t* vol;
    unsigned int cluster;
    unsigned int sector;
    unsigned int pos;
    unsigned int left;
    int failed;
    unsigned char buf[512];
} reader_t;

static volume_t* active;

static void stream_select(volume_t* v)
{
    if (active == v)
        return;
    if (active)
        vol_capture(active);
    vol_use(v);
    active = v;
}

static void writer_open(writer_t* w, volume_t* v)
{
    w->vol = v;
    w->first = w->cluster = 0;
    w->sector = w->fill = w->total = 0;
    w->failed = 0;
}

static void writer_flush(writer_t* w)
{
    if (w->failed || w->fill == 0)
        return;

    stream_select(w->vol);

    if (w->cluster == 0 || w->sector == fs_sb.csec)
    {
        unsigned int next = fs_alloc_cluster();

        if (next == 0)
        {
            w->failed = 1;
            return;
        }
        if (w->cluster != 0)
            fs_fat_link(w->cluster, next);
        else
            w->first = next;
        w->cluster = next;
        w->sector = 0;
    }

    for (unsigned int i = w->fill; i < 512u; i++)
        w->buf[i] = 0;

    if (fs_write_lba(fs_cluster_lba(w->cluster) + w->sector, w->buf) != 0)
        w->failed = 1;

    w->sector++;
    w->fill = 0;
}

static void writer_put(writer_t* w, const void* data, unsigned int len)
{
    const unsigned char* p = data;

    while (len > 0 && !w->failed)
    {
        unsigned int n = 512u - w->fill;

        if (n > len)
            n = len;
        for (unsigned int i = 0; i < n; i++)
            w->buf[w->fill + i] = p[i];

        w->fill += n;
        w->total += n;
        p += n;
        len -= n;

        if (w->fill == 512u)
            writer_flush(w);
    }
}

static void writer_put32(writer_t* w, unsigned int v)
{
    writer_put(w, &v, 4);
}

static void reader_open(reader_t* r, volume_t* v,
                        unsigned int first, unsigned int size)
{
    r->vol = v;
    r->cluster = first;
    r->sector = 0;
    r->pos = 512u;
    r->left = size;
    r->failed = 0;
}

static int reader_get(reader_t* r, void* out, unsigned int len)
{
    unsigned char* p = out;

    if (r->failed || len > r->left)
    {
        r->failed = 1;
        return 0;
    }

    while (len > 0)
    {
        if (r->pos == 512u)
        {
            stream_select(r->vol);

            if (r->sector == fs_sb.csec)
            {
                r->cluster = fs_fat_get(r->cluster);
                r->sector = 0;
            }
            if (r->cluster < 1 || r->cluster > fs_sb.clusters ||
                fs_read_lba(fs_cluster_lba(r->cluster) + r->sector, r->buf) != 0)
            {
                r->failed = 1;
                return 0;
            }
            r->sector++;
            r->pos = 0;
        }

        unsigned int n = 512u - r->pos;

        if (n > len)
            n = len;
        for (unsigned int i = 0; i < n; i++)
            p[i] = r->buf[r->pos + i];

        r->pos += n;
        r->left -= n;
        p += n;
        len -= n;
    }

    return 1;
}

static unsigned int reader_get32(reader_t* r)
{
    unsigned int v = 0;

    if (!reader_get(r, &v, 4))
        return 0;
    return v;
}

static unsigned int crc32_add(unsigned int crc, const unsigned char* p,
                              unsigned int n)
{
    static unsigned int table[256];

    if (table[1] == 0)
    {
        for (unsigned int i = 0; i < 256; i++)
        {
            unsigned int c = i;

            for (int k = 0; k < 8; k++)
                c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    }

    crc = ~crc;
    while (n--)
        crc = table[(crc ^ *p++) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

static void entry_pack(unsigned char* h, unsigned int index, const DirEntry* e)
{
    for (unsigned int i = 0; i < SB_ENTRY_BYTES; i++)
        h[i] = 0;

    h[0] = (unsigned char)index;
    h[1] = (unsigned char)(index >> 8);
    h[2] = (unsigned char)e->parent;
    h[3] = (unsigned char)(e->parent >> 8);
    h[4] = e->type;
    for (int i = 0; i < MAX_FILENAME - 1 && e->name[i]; i++)
        h[8 + i] = (unsigned char)e->name[i];
    *(unsigned int*)(h + 40) = e->type == FS_TYPE_FILE ? e->size : 0;
}

typedef struct
{
    unsigned short index;
    DirEntry e;
} snap_t;

static int entry_skipped(int index)
{
    int cdrom = cdrom_container_dir();

    for (int depth = 0; index > 0 && depth < FS_MAX_PATH_DEPTH; depth++)
    {
        if (index == cdrom)
            return 1;
        index = directory[index].parent;
    }
    return 0;
}

static void two_digits(char* out, int* pos, int v)
{
    out[(*pos)++] = (char)('0' + (v / 10) % 10);
    out[(*pos)++] = (char)('0' + v % 10);
}

static void backup_name(char* out)
{
    int day, month, year, hour, minute, second;
    int pos = 0;

    get_date(&day, &month, &year);
    get_time(&hour, &minute, &second);

    out[pos++] = 's'; out[pos++] = 'y'; out[pos++] = 's'; out[pos++] = '-';
    two_digits(out, &pos, year % 100);
    two_digits(out, &pos, month);
    two_digits(out, &pos, day);
    out[pos++] = '-';
    two_digits(out, &pos, hour);
    two_digits(out, &pos, minute);
    two_digits(out, &pos, second);
    for (const char* e = SB_EXT; *e; e++)
        out[pos++] = *e;
    out[pos] = '\0';
}

static int disk_is_blank(int drive)
{
    unsigned char sector[512];
    ata_drive_t* d = ata_get_drive(drive);

    if (!d || d->sectors < FS_MIN_SECTORS)
        return 0;

    for (unsigned int lba = 0; lba <= 2048u; lba++)
    {
        if (ata_read_sector_d(drive, lba, sector) != 0)
            return 0;
        for (int i = 0; i < 512; i++)
            if (sector[i] != 0)
                return 0;
    }
    return 1;
}

static int create_data_volume(int drive)
{
    fs_ram_mode = 0;
    fs_current_drive = drive;
    fs_part_lba = 0;

    if (fs_format_layout(fs_total_sectors_here()) != 0)
        return 0;

    for (int i = 0; i < fs_dir_cap; i++)
        fs_entry_clear(i);
    directory[0].used = 1;
    directory[0].type = FS_TYPE_DIR;
    strcpy(directory[0].name, "/");
    current_dir = 0;
    fs_save_directory();
    fs_mark_formatted(0);
    return fs_drive_has_fs_at(drive, 0);
}

static int write_archive(writer_t* w, reader_t* r, volume_t* src,
                         const snap_t* snap, unsigned int count,
                         unsigned int max_index, unsigned long long bytes)
{
    unsigned char h[SB_ENTRY_BYTES];
    unsigned long long done = 0;
    unsigned int shown = 0;

    writer_put(w, "NWSYSBK1", 8);
    writer_put32(w, SB_VERSION);
    writer_put32(w, count);
    writer_put32(w, max_index);
    writer_put32(w, 0);

    for (unsigned int n = 0; n < count && !w->failed; n++)
    {
        const DirEntry* e = &snap[n].e;
        unsigned int crc;
        unsigned int left = e->type == FS_TYPE_FILE ? e->size : 0;

        entry_pack(h, snap[n].index, e);
        writer_put(w, h, SB_ENTRY_BYTES);
        crc = crc32_add(0, h, SB_ENTRY_BYTES);
        reader_open(r, src, e->first, left);

        while (left > 0 && !w->failed)
        {
            unsigned int raw = left > NWLZ_BLOCK ? NWLZ_BLOCK : left;
            unsigned int packed;

            if (!reader_get(r, block_raw, raw))
            {
                print_error("\nRead error in file: ");
                print(e->name);
                putchar_os('\n');
                return 0;
            }
            crc = crc32_add(crc, block_raw, raw);
            packed = nwlz_compress(block_raw, raw, block_packed, raw - 1u);

            writer_put32(w, raw);
            if (packed)
            {
                writer_put32(w, packed);
                writer_put(w, block_packed, packed);
            }
            else
            {
                writer_put32(w, raw | SB_RAW_FLAG);
                writer_put(w, block_raw, raw);
            }

            left -= raw;
            done += raw;

            if (bytes && (unsigned int)(done * 10u / bytes) > shown)
            {
                shown = (unsigned int)(done * 10u / bytes);
                print("  ");
                print_int((int)shown * 10);
                print("%");
            }
        }

        writer_put32(w, crc);
    }

    writer_put(w, "NWSYSEND", 8);
    writer_put32(w, count);
    writer_flush(w);
    putchar_os('\n');
    return !w->failed;
}

typedef struct
{
    unsigned int count;
    unsigned int max_index;
    unsigned long long data_bytes;
    unsigned long long clusters;
} archive_info_t;

static unsigned char bits_used[8192], bits_dir[8192], bits_parent[8192];

#define BIT_GET(a, i) ((a)[(i) >> 3] & (1u << ((i) & 7u)))
#define BIT_SET(a, i) ((a)[(i) >> 3] |= (unsigned char)(1u << ((i) & 7u)))

static int walk_archive(reader_t* r, volume_t* dst, unsigned int csz,
                        archive_info_t* info)
{
    static writer_t w;
    unsigned char h[SB_ENTRY_BYTES];
    char magic[8];

    if (!reader_get(r, magic, 8) || strncmp(magic, "NWSYSBK1", 8) != 0 ||
        reader_get32(r) != SB_VERSION)
        return 0;

    info->count = reader_get32(r);
    info->max_index = reader_get32(r);
    (void)reader_get32(r);
    info->data_bytes = 0;
    info->clusters = 0;

    if (r->failed || info->count >= FS_DIR_MAX_ENTRIES ||
        info->max_index >= FS_DIR_MAX_ENTRIES - 1)
        return 0;

    for (unsigned int i = 0; i < sizeof(bits_used); i++)
        bits_used[i] = bits_dir[i] = bits_parent[i] = 0;
    BIT_SET(bits_used, 0);
    BIT_SET(bits_dir, 0);

    for (unsigned int n = 0; n < info->count; n++)
    {
        unsigned int index, parent, type, size, left, crc;

        if (!reader_get(r, h, SB_ENTRY_BYTES))
            return 0;

        index = h[0] | ((unsigned int)h[1] << 8);
        parent = h[2] | ((unsigned int)h[3] << 8);
        type = h[4];
        size = *(unsigned int*)(h + 40);

        if (index == 0 || index > info->max_index || BIT_GET(bits_used, index) ||
            parent > info->max_index || h[8] == 0 || h[39] != 0 ||
            (type != FS_TYPE_FILE && type != FS_TYPE_DIR) ||
            size > MAX_FILE_SIZE || (type == FS_TYPE_DIR && size != 0))
            return 0;

        BIT_SET(bits_used, index);
        BIT_SET(bits_parent, parent);
        if (type == FS_TYPE_DIR)
            BIT_SET(bits_dir, index);

        info->data_bytes += size;
        info->clusters += (size + (unsigned long long)csz - 1u) / csz;

        if (dst)
        {
            writer_open(&w, dst);
        }

        crc = crc32_add(0, h, SB_ENTRY_BYTES);

        for (left = size; left > 0; )
        {
            unsigned int raw = reader_get32(r);
            unsigned int stored = reader_get32(r);
            unsigned int len = stored & ~SB_RAW_FLAG;

            if (r->failed || raw == 0 || raw > NWLZ_BLOCK || raw > left ||
                len == 0 || len > NWLZ_BLOCK)
                return 0;

            if (stored & SB_RAW_FLAG)
            {
                if (len != raw || !reader_get(r, block_raw, raw))
                    return 0;
            }
            else if (!reader_get(r, block_packed, len) ||
                     !nwlz_decompress(block_packed, len, block_raw, raw))
                return 0;

            crc = crc32_add(crc, block_raw, raw);
            if (dst)
            {
                writer_put(&w, block_raw, raw);
                if (w.failed)
                    return 0;
            }
            left -= raw;
        }

        if (reader_get32(r) != crc || r->failed)
            return 0;

        if (dst)
        {
            writer_flush(&w);
            if (w.failed)
                return 0;
            stream_select(dst);

            DirEntry* e = &directory[index];
            fs_entry_clear((int)index);
            e->used = 1;
            e->type = (uint8_t)type;
            e->parent = (uint16_t)parent;
            for (int i = 0; i < MAX_FILENAME; i++)
                e->name[i] = (char)h[8 + i];
            e->size = size;
            e->first = w.first;

            if (n % 16u == 0)
                putchar_os('.');
        }
    }

    for (unsigned int i = 0; i <= info->max_index; i++)
        if (BIT_GET(bits_parent, i) && !BIT_GET(bits_dir, i))
            return 0;

    return reader_get(r, magic, 8) && strncmp(magic, "NWSYSEND", 8) == 0 &&
           reader_get32(r) == info->count && !r->failed;
}

typedef struct
{
    int drive;
    unsigned int base;
    unsigned int first;
    unsigned int size;
    char name[MAX_FILENAME];
} found_t;

static found_t found[SB_MAX_LIST];

static int scan_backups(void)
{
    volume_t vol;
    int n = 0;

    for (int d = 0; d < ata_drive_count() && n < SB_MAX_LIST; d++)
    {
        unsigned int base = fs_drive_fs_base(d);
        int bdir = -1;

        if (base == 0xFFFFFFFFu || !vol_open(&vol, d, base))
            continue;

        for (int i = 1; i < fs_dir_cap; i++)
            if (directory[i].used && directory[i].parent == 0 &&
                directory[i].type == FS_TYPE_DIR &&
                strcmp(directory[i].name, SB_DIR) == 0)
                bdir = i;

        for (int i = 1; i < fs_dir_cap && n < SB_MAX_LIST; i++)
        {
            if (!directory[i].used || directory[i].type != FS_TYPE_FILE ||
                (directory[i].parent != 0 && directory[i].parent != bdir) ||
                !fs_name_ends_with(directory[i].name, SB_EXT))
                continue;

            found[n].drive = d;
            found[n].base = base;
            found[n].first = directory[i].first;
            found[n].size = directory[i].size;
            strcpy(found[n].name, directory[i].name);
            n++;
        }
    }

    return n;
}

static void print_backups(int n)
{
    for (int i = 0; i < n; i++)
    {
        ata_drive_t* d = ata_get_drive(found[i].drive);

        print("  [");
        putchar_os("123456789ABCDEFG"[i]);
        print("]  ");
        putchar_os(d->letter);
        print(":  ");
        print(found[i].name);
        print("  (");
        print_size_human(found[i].size);
        print(")\n");
    }
}

void sysback_list(void)
{
    session_begin();
    int n = scan_backups();
    session_end();

    if (n == 0)
        print("No .sysback backups found. Create one with: sudo backup-before\n");
    else
        print_backups(n);
}

int sysback_create(void)
{
    volume_t src, dst;
    static writer_t w;
    static reader_t r;
    static char name[MAX_FILENAME];
    unsigned int base = 0;
    int drives[MAX_DRIVES];
    int drive_count = 0;
    int source, target;
    unsigned int count = 0, max_index = 0, n = 0;
    unsigned long long bytes = 0;
    snap_t* snap;
    unsigned long snap_bytes;
    int ok = 0;

    session_begin();

    source = recovery_find_system(-1, &base);
    if (source < 0 || !vol_open(&src, source, base))
    {
        print_error("No installed NwOS found on any disk, nothing to back up.\n");
        print("(In live mode the RAM filesystem is not backed up.)\n");
        session_end();
        return 0;
    }

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (!directory[i].used || entry_skipped(i))
            continue;
        count++;
        max_index = (unsigned int)i;
        if (directory[i].type == FS_TYPE_FILE)
            bytes += directory[i].size;
    }

    snap_bytes = (unsigned long)(count + 1u) * sizeof(snap_t);
    snap = fs_mem_alloc(snap_bytes);
    if (!snap)
    {
        print_error("Not enough memory.\n");
        session_end();
        return 0;
    }
    for (int i = 1; i < fs_dir_cap && n < count; i++)
    {
        if (!directory[i].used || entry_skipped(i))
            continue;
        snap[n].index = (unsigned short)i;
        snap[n].e = directory[i];
        n++;
    }

    print("System disk: ");
    recovery_print_drive(source);
    print("Data to back up: ");
    print_size_human(bytes);
    print(" in ");
    print_int((int)count);
    print(" entries\n\n");

    for (int d = 0; d < ata_drive_count(); d++)
        if (d != source)
            drives[drive_count++] = d;

    if (drive_count == 0)
    {
        print_error("No second disk. A backup must go to a different disk.\n");
        goto out;
    }

    target = recovery_pick_drive("Save the backup to which disk?", drives, drive_count);
    if (target < 0)
    {
        print("Backup cancelled.\n");
        goto out;
    }

    base = fs_drive_fs_base(target);
    if (base == 0xFFFFFFFFu)
    {
        if (!disk_is_blank(target))
        {
            print_error("This disk holds data in a format NwOS cannot write to.\n");
            print_error("It was left untouched. Choose an NwOS or an empty disk.\n");
            goto out;
        }
        print("The disk is completely empty; it needs a filesystem first.\n");
        if (!recovery_confirm("create"))
            goto out;
        if (!create_data_volume(target))
        {
            print_error("Could not create the filesystem.\n");
            goto out;
        }
        base = 0;
    }

    if (!vol_open(&dst, target, base))
    {
        print_error("Cannot open the target disk.\n");
        goto out;
    }

    int dir = -1;
    current_dir = 0;
    dir = fs_find(SB_DIR);
    if (dir < 0)
    {
        fs_quiet = 1;
        fs_mkdir(SB_DIR);
        fs_quiet = 0;
        dir = fs_find(SB_DIR);
    }
    if (dir < 0 || directory[dir].type != FS_TYPE_DIR)
    {
        print_error("Cannot create /backup on the target disk.\n");
        goto out;
    }

    backup_name(name);
    current_dir = (uint16_t)dir;
    if (fs_find(name) >= 0)
    {
        print_error("A backup with this time stamp already exists, try again.\n");
        goto out;
    }
    vol_capture(&dst);

    print("Compressing and writing /backup/");
    print(name);
    print("\n");

    active = &dst;
    writer_open(&w, &dst);
    ok = write_archive(&w, &r, &src, snap, count, max_index, bytes);

    if (ok)
    {
        archive_info_t info;

        print("Verifying...\n");
        reader_open(&r, &dst, w.first, w.total);
        ok = walk_archive(&r, 0, 4096u, &info);
        if (!ok)
            print_error("Verification failed.\n");
    }
    else if (w.failed)
        print_error("Write failed: the target disk is probably full.\n");

    stream_select(&dst);

    if (ok)
    {
        int slot = fs_dir_alloc_slot();

        if (slot < 0)
            ok = 0;
        else
        {
            fs_entry_clear(slot);
            directory[slot].used = 1;
            directory[slot].type = FS_TYPE_FILE;
            directory[slot].parent = (uint16_t)dir;
            strcpy(directory[slot].name, name);
            directory[slot].size = w.total;
            directory[slot].first = w.first;
            fs_save_directory();
        }
    }

    if (!ok && w.first)
    {
        fs_free_chain(w.first);
        fs_sb_save();
    }

    if (ok)
    {
        print_success("Backup complete: ");
        print_size_human(bytes);
        print(" -> ");
        print_size_human(w.total);
        print(" on disk ");
        putchar_os(ata_get_drive(target)->letter);
        print(":\n");
    }

out:
    active = 0;
    fs_mem_free(snap, snap_bytes);
    session_end();
    return ok;
}

int sysback_restore(void)
{
    volume_t src, dst;
    static reader_t r;
    archive_info_t info;
    unsigned int base = 0;
    int pick, target, n, total, seq;

    session_begin();

    n = scan_backups();
    if (n == 0)
    {
        print_error("No .sysback backups found on any disk.\n");
        goto fail;
    }

    print("Backups:\n");
    print_backups(n);
    print("Choose a number (Esc cancels): ");
    for (;;)
    {
        int k = keyboard_getkey();

        if (k == 27 || k == KEY_ESC)
        {
            print("\nRestore cancelled.\n");
            goto fail;
        }
        if (k >= '1' && k <= '9')
            pick = k - '1';
        else if (k >= 'a' && k <= 'g')
            pick = k - 'a' + 9;
        else
            continue;
        if (pick < n)
            break;
    }
    putchar_os("123456789ABCDEFG"[pick]);
    putchar_os('\n');

    target = recovery_find_system(found[pick].drive, &base);
    if (target < 0)
    {
        print_error("No NwOS system disk found to restore onto.\n");
        goto fail;
    }

    if (!vol_open(&src, found[pick].drive, found[pick].base))
    {
        print_error("Cannot open the backup disk.\n");
        goto fail;
    }
    fs_ram_mode = 0;
    fs_current_drive = target;
    fs_part_lba = base;
    total = (int)fs_total_sectors_here();

    print("Checking the backup before touching anything...\n");
    active = 0;
    reader_open(&r, &src, found[pick].first, found[pick].size);
    if (!walk_archive(&r, 0, 4096u, &info))
    {
        print_error("The backup is damaged. Nothing was changed.\n");
        goto fail;
    }
    if (info.data_bytes + (info.max_index + 2ull) * sizeof(DirEntry) +
        info.count * 4096ull + 4u * SIZE_MB >
        (unsigned long long)(unsigned int)total * 512ull)
    {
        print_error("The system partition is too small for this backup.\n");
        goto fail;
    }

    print("\nEverything on this disk's system partition will be replaced:\n  ");
    recovery_print_drive(target);
    if (!recovery_confirm("restore"))
        goto fail;

    stream_select(&src);
    active = 0;
    fs_ram_mode = 0;
    seq = (int)fs_max_seq() + 1;
    fs_current_drive = target;
    fs_part_lba = base;

    if (fs_format_layout((unsigned int)total) != 0 ||
        fs_dir_reserve((int)info.max_index + 2) != 0)
    {
        print_error("Cannot prepare the system partition.\n");
        goto fail;
    }
    for (int i = 0; i < fs_dir_cap; i++)
        fs_entry_clear(i);
    directory[0].used = 1;
    directory[0].type = FS_TYPE_DIR;
    strcpy(directory[0].name, "/");
    directory[info.max_index + 1].used = 1;
    directory[info.max_index + 1].type = FS_TYPE_FILE;
    strcpy(directory[info.max_index + 1].name, "death.bsod");
    fs_sb.seq = (unsigned int)seq;
    fs_dir_deferred = 0;
    fs_save_directory();
    vol_capture(&dst);

    print("Restoring");
    active = &dst;
    reader_open(&r, &src, found[pick].first, found[pick].size);
    if (!walk_archive(&r, &dst, 4096u, &info))
    {
        print_error("\nRestore failed. Run recovery again.\n");
        goto fail;
    }
    stream_select(&dst);
    fs_entry_clear((int)info.max_index + 1);
    fs_save_directory();
    active = 0;
    print_success("\nSystem restored from the backup.\n");
    session_end();
    return 1;

fail:
    active = 0;
    session_end();
    return 0;
}
