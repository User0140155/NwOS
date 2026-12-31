#include "../nwos_internal.h"
#include "../../../drivers/usb/msd.h"
#include "usbfs.h"
#include "../../../drivers/disk.h"

#define COPY_LIMIT (32u * 1024u * 1024u)

#define INTERNAL_MAX 4
#define VOLUMES (USB_MSD_MAX + INTERNAL_MAX)

static struct
{
    fat_volume fat;
    ntfs_volume ntfs;
    uint32_t serial;
    int kind, tried;
} mounted[USB_MSD_MAX];

static struct { ntfs_volume ntfs; int disk; } internal[INTERNAL_MAX];
static int internal_count = -1;

static int dev_read(void* ctx, uint32_t lba, uint32_t count, void* buffer)
{ return usb_msd_read((int)(uintptr_t)ctx, lba, count, buffer); }

static int dev_write(void* ctx, uint32_t lba, uint32_t count, const void* buffer)
{ return usb_msd_write((int)(uintptr_t)ctx, lba, count, buffer); }

static int disk_read(void* ctx, uint32_t lba, uint32_t count, void* buffer)
{
    uint8_t* out = buffer;
    for (uint32_t i = 0; i < count; i++)
        if (ata_read_sector_d((int)(uintptr_t)ctx, lba + i, out + i * 512u))
            return 0;
    return 1;
}

static uint32_t le32(const uint8_t* p)
{ return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The first sectors of the NTFS partitions of a disk: a bare volume, an MBR
 * (with logical drives) or a GPT.  Returns how many were stored. */
static int find_ntfs(const fat_dev* dev, uint32_t* start, int max)
{
    static uint8_t table[512], probe[512], entries[512];
    int found = 0;

    if (max <= 0 || !dev->read(dev->ctx, 0, 1, table)) return 0;
    if (ntfs_is_boot_sector(table)) { start[0] = 0; return 1; }
    if (table[510] != 0x55 || table[511] != 0xAA) return 0;

    if (table[450] == 0xEE)                             /* GPT */
    {
        if (!dev->read(dev->ctx, 1, 1, table) || table[0] != 'E' ||
            table[1] != 'F' || table[2] != 'I') return 0;
        uint32_t lba = le32(table + 72), total = le32(table + 80),
                 size = le32(table + 84);
        if (size < 128 || size > 512 || 512 % size) return 0;
        if (total > 128) total = 128;
        for (uint32_t i = 0; i < total && found < max; i++)
        {
            uint32_t at = i % (512 / size);
            if (!at && !dev->read(dev->ctx, lba + i / (512 / size), 1, entries))
                break;
            const uint8_t* e = entries + at * size;
            uint32_t first = le32(e + 32);
            if (!first || le32(e + 36)) continue;       /* empty, or past 2 TB */
            if (dev->read(dev->ctx, first, 1, probe) && ntfs_is_boot_sector(probe))
                start[found++] = first;
        }
        return found;
    }

    uint32_t extended = 0;
    for (int i = 0; i < 4 && found < max; i++)
    {
        const uint8_t* e = table + 446 + i * 16;
        uint32_t first = le32(e + 8);
        if (!e[4] || !first) continue;
        if (e[4] == 0x05 || e[4] == 0x0F) { extended = first; continue; }
        if (dev->read(dev->ctx, first, 1, probe) && ntfs_is_boot_sector(probe))
            start[found++] = first;
    }
    for (uint32_t at = extended, n = 0; at && n < 16 && found < max; n++)
    {
        if (!dev->read(dev->ctx, at, 1, table) || table[510] != 0x55) break;
        uint32_t first = at + le32(table + 446 + 8);
        if (table[446 + 4] && dev->read(dev->ctx, first, 1, probe) &&
            ntfs_is_boot_sector(probe))
            start[found++] = first;
        uint32_t next = le32(table + 446 + 16 + 8);
        at = next ? extended + next : 0;
    }
    return found;
}

static void find_internal(void)
{
    if (internal_count >= 0) return;
    internal_count = 0;
    for (int d = 0; d < ata_drive_count() && internal_count < INTERNAL_MAX; d++)
    {
        ata_drive_t* drive = ata_get_drive(d);
        uint32_t start[INTERNAL_MAX];
        if (!drive) continue;
        fat_dev dev = { disk_read, 0, (void*)(uintptr_t)d, drive->sectors };
        int n = find_ntfs(&dev, start, INTERNAL_MAX - internal_count);
        for (int i = 0; i < n; i++)
            if (ntfs_mount(&internal[internal_count].ntfs, &dev, start[i]) == FAT_OK)
                internal[internal_count++].disk = d;
    }
}

int usbfs_usb_count(void) { return usb_msd_count(); }

int usbfs_count(void)
{
    find_internal();
    return usb_msd_count() + internal_count;
}

int usbfs_kind(int volume)
{
    int usb = usb_msd_count();
    if (volume < 0 || volume >= usbfs_count()) return USBFS_NONE;
    if (volume >= usb) return USBFS_NTFS;

    uint32_t serial = usb_msd_serial(volume);
    if (mounted[volume].serial != serial || !mounted[volume].tried)
    {
        fat_dev dev = { dev_read, dev_write, (void*)(uintptr_t)volume,
                        usb_msd_blocks(volume) };
        uint32_t start;
        mounted[volume].serial = serial;
        mounted[volume].tried = 1;
        mounted[volume].kind = USBFS_NONE;
        if (find_ntfs(&dev, &start, 1) &&
            ntfs_mount(&mounted[volume].ntfs, &dev, start) == FAT_OK)
            mounted[volume].kind = USBFS_NTFS;
        else if (fat_mount(&mounted[volume].fat, &dev) == FAT_OK)
            mounted[volume].kind = mounted[volume].fat.type;
    }
    return mounted[volume].kind;
}

static ntfs_volume* ntfs_of(int volume)
{
    if (usbfs_kind(volume) != USBFS_NTFS) return 0;
    int usb = usb_msd_count();
    return volume < usb ? &mounted[volume].ntfs : &internal[volume - usb].ntfs;
}

fat_volume* usbfs_volume(int volume)
{
    int kind = usbfs_kind(volume);
    return kind == USBFS_FAT16 || kind == USBFS_FAT32 ? &mounted[volume].fat : 0;
}

const char* usbfs_model(int volume)
{
    int usb = usb_msd_count();
    if (volume < 0 || volume >= usbfs_count()) return "";
    if (volume < usb) return usb_msd_model(volume);
    ata_drive_t* drive = ata_get_drive(internal[volume - usb].disk);
    return drive ? drive->model : "";
}

const char* usbfs_label(int volume)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n && n->label[0]) return n->label;
    if (v && v->label[0]) return v->label;
    return usbfs_model(volume);
}

uint64_t usbfs_bytes(int volume)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n) return n->clusters * n->cluster;
    if (v) return (uint64_t)v->clusters * v->per_cluster * 512u;
    return volume >= 0 && volume < usb_msd_count()
         ? (uint64_t)usb_msd_blocks(volume) * 512u : 0;
}

uint64_t usbfs_free_bytes(int volume)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n) return ntfs_free_clusters(n) * n->cluster;
    if (v) return (uint64_t)v->free_clusters * v->per_cluster * 512u;
    return 0;
}

int usbfs_lookup(int volume, const char* path, fat_entry* out)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n) return ntfs_lookup(n, path, out);
    return v ? fat_lookup(v, path, out) : FAT_EIO;
}

int usbfs_list(int volume, const char* dir, int index, fat_entry* out)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n) return ntfs_list(n, dir, index, out);
    return v ? fat_list(v, dir, index, out) : FAT_EIO;
}

long usbfs_read(int volume, const fat_entry* file, uint32_t offset,
                void* buffer, uint32_t length)
{
    ntfs_volume* n = ntfs_of(volume);
    fat_volume* v = usbfs_volume(volume);
    if (n) return ntfs_read(n, file, offset, buffer, length);
    return v ? fat_read(v, file, offset, buffer, length) : FAT_EIO;
}

void usbfs_short_name(const char* in, char* out, int cap)
{
    int len = 0, dot = -1;
    while (in[len]) { if (in[len] == '.') dot = len; len++; }
    int ext = dot > 0 && len - dot <= 8 ? len - dot : 0;
    int keep = len - ext;
    if (keep + ext > cap - 1) keep = cap - 1 - ext;
    int n = 0;
    for (int i = 0; i < keep; i++)
    {
        uint8_t c = (uint8_t)in[i];
        if (c >= 0x80 && (c & 0xC0) == 0x80) continue;  /* one '_' per letter */
        out[n++] = c >= 127 || c == ' ' ? '_' : (char)c;
    }
    for (int i = len - ext; i < len; i++) out[n++] = in[i];
    out[n] = '\0';
}

int usbfs_import(int drive, const char* usb_path, const char* to, const char** error)
{
    fat_entry e;
    char dir[256], leaf[MAX_FILENAME];
    int ok = 0;

    *error = "no readable drive";
    if (!usbfs_kind(drive)) return 0;
    int r = usbfs_lookup(drive, usb_path, &e);
    if (r != FAT_OK) { *error = fat_error(r); return 0; }
    if (e.is_dir) { *error = "folders cannot be copied yet"; return 0; }
    if (e.size > COPY_LIMIT) { *error = "file is larger than 32 MB"; return 0; }

    *error = "bad destination";
    if (!fs_split_file_path(to, dir, sizeof(dir), leaf)) return 0;
    int parent = fs_resolve_dir_path(dir);
    if (parent < 0) return 0;

    unsigned long size = e.size ? e.size : 1;
    unsigned char* data = fs_mem_alloc(size);
    if (!data) { *error = "not enough memory"; return 0; }
    if (usbfs_read(drive, &e, 0, data, e.size) == (long)e.size)
    {
        uint16_t saved = current_dir;
        int quiet = fs_quiet;
        current_dir = (uint16_t)parent;
        ok = fs_write_binary(leaf, data, e.size);
        fs_quiet = quiet;
        current_dir = saved;
        *error = "could not write the file (no space?)";
    }
    else
        *error = "the drive did not answer";
    fs_mem_free(data, size);
    return ok;
}

int usbfs_save(int drive, const char* usb_path, const void* data, uint32_t size,
               const char** error)
{
    fat_volume* v = usbfs_volume(drive);
    *error = usbfs_kind(drive) == USBFS_NTFS ? "NTFS is read-only"
                                             : "no writable flash drive";
    if (!v) return 0;
    int r = fat_write_file(v, usb_path, data, size);
    usb_msd_flush(drive);
    if (r != FAT_OK) *error = fat_error(r);
    return r == FAT_OK;
}

int usbfs_export(int drive, const char* from, const char* usb_path, const char** error)
{
    unsigned int size = fs_get_file_size_path(from), got = 0;
    unsigned char probe;
    int ok = 0;

    *error = "cannot read the source file";
    if (!size && !fs_read_binary_path(from, &probe, 1, &got)) return 0;
    if (size > COPY_LIMIT) { *error = "file is larger than 32 MB"; return 0; }
    unsigned char* data = fs_mem_alloc(size ? size : 1);
    if (!data) { *error = "not enough memory"; return 0; }
    if (!size || (fs_read_binary_path(from, data, size, &got) && got == size))
        ok = usbfs_save(drive, usb_path, data, size, error);
    fs_mem_free(data, size ? size : 1);
    return ok;
}

/* ---------- the `usb` command ------------------------------------------- */

static const char* word(const char* p, char* out, int cap)
{
    int n = 0;
    while (*p == ' ') p++;
    char quote = *p == '"' ? *p++ : 0;
    while (*p && (quote ? *p != quote : *p != ' '))
    {
        if (n + 1 < cap) out[n++] = *p;
        p++;
    }
    if (quote && *p == quote) p++;
    out[n] = '\0';
    return p;
}

static void number(uint32_t value)
{
    char text[12];
    int n = 11;
    text[n] = '\0';
    do { text[--n] = (char)('0' + value % 10); value /= 10; } while (value);
    print(text + n);
}

static const char* leaf_of(const char* path)
{
    const char* leaf = path;
    for (const char* p = path; *p; p++)
        if (*p == '/') leaf = p + 1;
    return leaf;
}

static void join(char* out, int cap, const char* dir, const char* leaf)
{
    int n = 0;
    while (dir[n] && n < cap - 2) { out[n] = dir[n]; n++; }
    if (!n || out[n - 1] != '/') out[n++] = '/';
    while (*leaf && n < cap - 1) out[n++] = *leaf++;
    out[n] = '\0';
}

void cmd_usb(const char* args)
{
    char verb[8], a[200], b[200], target[256];
    const char* error = "";
    int drive = 0;
    const char* p = word(args ? args : "", verb, sizeof(verb));

    /* "usb 2 ls" picks the second drive */
    if (verb[0] >= '1' && verb[0] <= '8' && !verb[1])
    {
        drive = verb[0] - '1';
        p = word(p, verb, sizeof(verb));
    }
    p = word(p, a, sizeof(a));
    word(p, b, sizeof(b));

    int count = usbfs_count();
    if (drive >= count)
    {
        print("No flash drive or NTFS disk found. (USB 3 / xHCI ports only.)\n");
        return;
    }

    if (!verb[0])
    {
        for (int i = 0; i < count; i++)
        {
            int kind = usbfs_kind(i);
            print("Drive "); number((uint32_t)i + 1);
            print(i < usbfs_usb_count() ? " (USB): " : " (disk): ");
            print(usbfs_label(i)); print("  ");
            number((uint32_t)(usbfs_bytes(i) >> 20)); print(" MB");
            if (kind)
            {
                print(kind == USBFS_NTFS ? "  NTFS read-only, " :
                      kind == USBFS_FAT32 ? "  FAT32, " : "  FAT16, ");
                number((uint32_t)(usbfs_free_bytes(i) >> 20));
                print(" MB free\n");
            }
            else
                print("  no FAT16/FAT32/NTFS file system\n");
        }
        print("usb [n] ls [dir] | get <file> [to] | put <file> [to] | mkdir <dir> | rm <file>\n");
        return;
    }

    if (!usbfs_kind(drive))
    { print_error("This drive has no FAT16/FAT32/NTFS file system.\n"); return; }
    fat_volume* v = usbfs_volume(drive);
    if (!v && (strcmp(verb, "put") == 0 || strcmp(verb, "mkdir") == 0 ||
               strcmp(verb, "rm") == 0))
    { print_error("NTFS is read-only.\n"); return; }

    if (strcmp(verb, "ls") == 0)
    {
        fat_entry e;
        int r = 0;
        for (int i = 0; (r = usbfs_list(drive, a[0] ? a : "/", i, &e)) == 1; i++)
        {
            print(e.is_dir ? "  [dir]  " : "         ");
            print(e.name);
            if (!e.is_dir) { print("  "); number(e.size); }
            print("\n");
        }
        if (r < 0) { print_error(fat_error(r)); print_error("\n"); }
        return;
    }

    if (!a[0]) { print_error("Which file?\n"); return; }

    if (strcmp(verb, "get") == 0)
    {
        char name[MAX_FILENAME];
        usbfs_short_name(leaf_of(a), name, sizeof(name));
        if (!b[0]) join(target, sizeof(target), ".", name);
        else if (fs_resolve_dir_path(b) >= 0) join(target, sizeof(target), b, name);
        else join(target, sizeof(target), b[0] == '/' ? "" : ".", b);
        if (usbfs_import(drive, a, target, &error)) print_success("Copied.\n");
        else { print_error("usb get: "); print_error(error); print_error("\n"); }
    }
    else if (strcmp(verb, "put") == 0)
    {
        fat_entry e;
        if (!b[0]) join(target, sizeof(target), "/", leaf_of(a));
        else if (fat_lookup(v, b, &e) == FAT_OK && e.is_dir)
            join(target, sizeof(target), b, leaf_of(a));
        else join(target, sizeof(target), b[0] == '/' ? "" : "/", b[0] == '/' ? b + 1 : b);
        if (usbfs_export(drive, a, target, &error)) print_success("Copied to the flash drive.\n");
        else { print_error("usb put: "); print_error(error); print_error("\n"); }
    }
    else if (strcmp(verb, "mkdir") == 0 || strcmp(verb, "rm") == 0)
    {
        join(target, sizeof(target), a[0] == '/' ? "" : "/", a[0] == '/' ? a + 1 : a);
        int r = verb[0] == 'm' ? fat_mkdir(v, target) : fat_remove(v, target);
        usb_msd_flush(drive);
        if (r != FAT_OK) { print_error(fat_error(r)); print_error("\n"); }
    }
    else
        print_error("Usage: usb [drive] ls|get|put|mkdir|rm\n");
}
