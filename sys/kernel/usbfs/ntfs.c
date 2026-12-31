#include "ntfs.h"

#define A_LIST        0x20
#define A_VOLUME_NAME 0x60
#define A_DATA        0x80
#define A_INDEX_ROOT  0x90
#define A_INDEX_ALLOC 0xA0

#define IO_SECTORS 64u
#define INDEX_MAX  4096u
#define DEPTH_MAX  8
#define LIST_BYTES 8192u

static uint8_t g_io[IO_SECTORS * 512u];         /* no reentrancy */
static uint8_t g_rec[NTFS_RECORD_MAX];          /* record being looked at */
static uint8_t g_dir[NTFS_RECORD_MAX];          /* folder being walked */
static uint8_t g_ext[NTFS_RECORD_MAX];          /* extension record */
static uint8_t g_index[DEPTH_MAX][INDEX_MAX];
static uint8_t g_alist[LIST_BYTES];

static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p)
{ return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16; }
static uint64_t get64(const uint8_t* p)
{ return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }
static void copy(void* d, const void* s, uint32_t n)
{ uint8_t* a = d; const uint8_t* b = s; while (n--) *a++ = *b++; }
static void zero(void* p, uint32_t n) { uint8_t* b = p; while (n--) *b++ = 0; }

/* bytes of the volume */
static int disk_read(ntfs_volume* v, uint64_t at, void* out, uint32_t length)
{
    uint8_t* to = out;
    while (length)
    {
        uint64_t lba = v->start + at / 512u;
        uint32_t skip = (uint32_t)(at % 512u);
        uint32_t sectors = (skip + length + 511u) / 512u;
        if (sectors > IO_SECTORS) sectors = IO_SECTORS;
        if (lba + sectors > 0xFFFFFFFFu) return 0;
        if (!v->dev.read(v->dev.ctx, (uint32_t)lba, sectors, g_io)) return 0;
        uint32_t take = sectors * 512u - skip;
        if (take > length) take = length;
        copy(to, g_io + skip, take);
        to += take; at += take; length -= take;
    }
    return 1;
}

/* every 512 bytes of a record end in a check value; put the real bytes back */
static int fixup(uint8_t* r, uint32_t size, const char* magic)
{
    for (int i = 0; i < 4; i++)
        if (r[i] != (uint8_t)magic[i]) return 0;
    uint32_t at = get16(r + 4), count = get16(r + 6);
    if (!count || (count - 1) * 512u > size || at + count * 2u > size) return 0;
    for (uint32_t i = 1; i < count; i++)
    {
        uint8_t* end = r + i * 512u - 2;
        if (end[0] != r[at] || end[1] != r[at + 1]) return 0;
        end[0] = r[at + i * 2];
        end[1] = r[at + i * 2 + 1];
    }
    return 1;
}

/* the next attribute of a type (and name) after `prev`, 0 = none */
static const uint8_t* attribute(ntfs_volume* v, const uint8_t* rec,
                                uint32_t type, const char* name,
                                const uint8_t* prev)
{
    uint32_t at = get16(rec + 20);
    if (prev) at = (uint32_t)(prev - rec) + get32(prev + 4);
    while (at + 24u <= v->record)
    {
        const uint8_t* a = rec + at;
        uint32_t t = get32(a), size = get32(a + 4);
        if (t == 0xFFFFFFFFu || size < 24u || size > v->record - at) return 0;
        if (t == type)
        {
            uint32_t n = a[9], off = get16(a + 10), i = 0;
            if (off + n * 2u <= size)
            {
                while (i < n && name[i] && get16(a + off + i * 2) == (uint8_t)name[i]) i++;
                if (i == n && !name[i]) return a;
            }
        }
        at += size;
    }
    return 0;
}

static int map_run(const uint8_t* a, uint64_t vcn, int64_t* lcn, uint64_t* run)
{
    uint32_t size = get32(a + 4), at = get16(a + 32);
    uint64_t first = get64(a + 16), here = 0;

    while (at < size && a[at])
    {
        uint32_t ln = a[at] & 15u, on = a[at] >> 4;
        uint64_t count = 0;
        int64_t delta = 0;
        at++;
        if (!ln || ln > 8u || on > 8u || at + ln + on > size) return 0;
        for (uint32_t i = 0; i < ln; i++) count |= (uint64_t)a[at + i] << (8 * i);
        at += ln;
        if (on)
        {
            uint64_t raw = 0;
            for (uint32_t i = 0; i < on; i++) raw |= (uint64_t)a[at + i] << (8 * i);
            if (on < 8u && (a[at + on - 1] & 0x80)) raw |= ~0ull << (8 * on);
            delta = (int64_t)raw;
            here += (uint64_t)delta;
        }
        at += on;
        if (vcn >= first && vcn < first + count)
        {
            *lcn = on ? (int64_t)(here + (vcn - first)) : -1;
            *run = count - (vcn - first);
            return 1;
        }
        first += count;
    }
    return 0;
}

/* read from one non-resident attribute, byte offset within the whole stream */
static int stream_read(ntfs_volume* v, const uint8_t* a, uint64_t at,
                       uint8_t* out, uint32_t length)
{
    while (length)
    {
        int64_t lcn;
        uint64_t run, vcn = at / v->cluster;
        uint32_t skip = (uint32_t)(at % v->cluster);
        if (!map_run(a, vcn, &lcn, &run)) return 0;
        uint64_t room = run * v->cluster - skip;
        uint32_t take = room < length ? (uint32_t)room : length;
        if (lcn < 0) zero(out, take);
        else if ((uint64_t)lcn >= v->clusters ||
                 !disk_read(v, (uint64_t)lcn * v->cluster + skip, out, take))
            return 0;
        out += take; at += take; length -= take;
    }
    return 1;
}

static int read_record(ntfs_volume* v, uint64_t number, uint8_t* out)
{
    const uint8_t* data = attribute(v, v->mft0, A_DATA, "", 0);
    if (!data || !data[8]) return 0;
    if (number * v->record >= get64(data + 48)) return 0;
    if (!stream_read(v, data, number * v->record, out, v->record)) return 0;
    return fixup(out, v->record, "FILE");
}

/* ---------- the data of a file ------------------------------------------ */

typedef struct {
    uint64_t size, initialized;
    uint32_t list;              /* bytes of attribute list, 0 = none */
    uint64_t record;
    int flags;
} data_info;

/* find the piece of the unnamed $DATA that holds `vcn`; loads it into g_ext */
static const uint8_t* data_piece(ntfs_volume* v, const data_info* info,
                                 uint64_t vcn)
{
    if (!info->list)
    {
        if (!read_record(v, info->record, g_ext)) return 0;
        return attribute(v, g_ext, A_DATA, "", 0);
    }
    uint64_t best = 0, best_vcn = 0;
    int found = 0;
    for (uint32_t at = 0; at + 26u <= info->list; )
    {
        const uint8_t* e = g_alist + at;
        uint32_t len = get16(e + 4);
        if (len < 26u || at + len > info->list) break;
        uint64_t start = get64(e + 8);
        if (get32(e) == A_DATA && !e[6] && start <= vcn &&
            (!found || start >= best_vcn))
        {
            best = get64(e + 16) & 0xFFFFFFFFFFFFull;
            best_vcn = start;
            found = 1;
        }
        at += len;
    }
    if (!found || !read_record(v, best, g_ext)) return 0;
    for (const uint8_t* a = 0; (a = attribute(v, g_ext, A_DATA, "", a)) != 0; )
        if (!a[8] || get64(a + 16) == best_vcn) return a;
    return 0;
}

static int data_open(ntfs_volume* v, uint64_t record, data_info* info)
{
    zero(info, sizeof(*info));
    info->record = record;
    if (!read_record(v, record, g_rec)) return FAT_EIO;

    const uint8_t* list = attribute(v, g_rec, A_LIST, "", 0);
    if (list)
    {
        if (!list[8])
        {
            uint32_t n = get32(list + 16), off = get16(list + 20);
            if (n > LIST_BYTES || off + n > get32(list + 4)) return FAT_EIO;
            copy(g_alist, list + off, n);
            info->list = n;
        }
        else
        {
            uint64_t n = get64(list + 48);
            if (n > LIST_BYTES || !stream_read(v, list, 0, g_alist, (uint32_t)n))
                return FAT_EIO;
            info->list = (uint32_t)n;
        }
    }
    const uint8_t* a = info->list ? data_piece(v, info, 0)
                                  : attribute(v, g_rec, A_DATA, "", 0);
    if (!a) return FAT_ENOENT;
    info->flags = get16(a + 12);
    if (!a[8]) info->size = info->initialized = get32(a + 16);
    else
    {
        info->size = get64(a + 48);
        info->initialized = get64(a + 56);
    }
    return FAT_OK;
}

long ntfs_read(ntfs_volume* v, const fat_entry* file, uint32_t offset,
               void* buffer, uint32_t length)
{
    data_info info;
    uint8_t* out = buffer;

    if (!v->mounted) return FAT_EIO;
    if (file->is_dir) return FAT_EKIND;
    int r = data_open(v, file->cluster, &info);
    if (r != FAT_OK) return r;
    if (info.flags & 0x40FF) return FAT_EKIND;  /* compressed or encrypted */
    if (offset >= info.size) return 0;
    if (length > info.size - offset) length = (uint32_t)(info.size - offset);

    uint32_t done = 0;
    while (done < length)
    {
        uint64_t at = (uint64_t)offset + done;
        uint32_t take = length - done;
        const uint8_t* a = data_piece(v, &info, at / v->cluster);
        if (!a) return FAT_EIO;
        if (!a[8])
        {
            uint32_t n = get32(a + 16), off = get16(a + 20);
            if (off + n > get32(a + 4) || at + take > n) return FAT_EIO;
            copy(out + done, a + off + at, take);
        }
        else if (at >= info.initialized)
            zero(out + done, take);
        else
        {
            if (at + take > info.initialized)
                take = (uint32_t)(info.initialized - at);
            /* stay inside this piece */
            uint64_t end = (get64(a + 24) + 1) * v->cluster;
            if (at >= end) return FAT_EIO;
            if (at + take > end) take = (uint32_t)(end - at);
            if (!stream_read(v, a, at, out + done, take)) return FAT_EIO;
        }
        done += take;
    }
    return (long)done;
}

/* ---------- folders ------------------------------------------------------ */

typedef struct {
    char name[FAT_NAME_MAX];
    int is_dir;
    uint32_t size;
    uint32_t record;
} listed;

static listed g_list[NTFS_LIST_MAX];
static int g_count;
static const ntfs_volume* g_list_volume;
static uint64_t g_list_record;

static void utf8_name(const uint8_t* from, uint32_t units, char* out, int cap)
{
    int n = 0;
    for (uint32_t i = 0; i < units; i++)
    {
        uint32_t c = get16(from + i * 2);
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < units)
        {
            uint32_t low = get16(from + i * 2 + 2);
            c = 0x10000 + ((c - 0xD800) << 10) + (low & 0x3FF);
            i++;
        }
        int need = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (n + need >= cap) break;
        if (need == 1) out[n++] = (char)c;
        else
        {
            out[n++] = (char)((0xF00 >> need) | (c >> (6 * (need - 1))));
            for (int k = need - 2; k >= 0; k--)
                out[n++] = (char)(0x80 | ((c >> (6 * k)) & 0x3F));
        }
    }
    out[n] = '\0';
}

static int walk(ntfs_volume* v, const uint8_t* header, const uint8_t* limit,
                const uint8_t* alloc, uint32_t block, int depth);

/* one index block and everything under it */
static int visit(ntfs_volume* v, const uint8_t* alloc, uint32_t block,
                 uint64_t vcn, int depth)
{
    if (depth >= DEPTH_MAX || !alloc || !alloc[8]) return 0;
    uint64_t unit = v->cluster <= block ? v->cluster : 512u;
    uint8_t* b = g_index[depth];
    if (!stream_read(v, alloc, vcn * unit, b, block) ||
        !fixup(b, block, "INDX")) return 0;
    return walk(v, b + 24, b + block, alloc, block, depth + 1);
}

static int walk(ntfs_volume* v, const uint8_t* header, const uint8_t* limit,
                const uint8_t* alloc, uint32_t block, int depth)
{
    const uint8_t* e = header + get32(header);

    while (e + 16 <= limit)
    {
        uint32_t len = get16(e + 8), key = get16(e + 10), flags = get16(e + 12);
        if (len < 16 || e + len > limit) return 0;
        if (flags & 1)
        {
            if (len < 24 || !visit(v, alloc, block, get64(e + len - 8), depth))
                return 0;
        }
        if (flags & 2) return 1;

        const uint8_t* n = e + 16;
        uint64_t record = get64(e) & 0xFFFFFFFFFFFFull;
        /* skip the DOS 8.3 twin and the file system's own files */
        if (key >= 66 && 66u + n[64] * 2u <= key && n[65] != 2 &&
            record >= 24 && record <= 0xFFFFFFFFu && g_count < NTFS_LIST_MAX)
        {
            listed* out = &g_list[g_count++];
            utf8_name(n + 66, n[64], out->name, FAT_NAME_MAX);
            out->is_dir = (get32(n + 56) & 0x10000000u) != 0;
            uint64_t size = get64(n + 48);
            out->size = size > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)size;
            out->record = (uint32_t)record;
        }
        e += len;
    }
    return 0;
}

static int load_folder(ntfs_volume* v, uint64_t record)
{
    if (g_list_volume == v && g_list_record == record) return FAT_OK;
    g_list_volume = 0;
    g_count = 0;
    if (!read_record(v, record, g_dir)) return FAT_EIO;
    const uint8_t* root = attribute(v, g_dir, A_INDEX_ROOT, "$I30", 0);
    if (!root || root[8]) return FAT_EKIND;
    const uint8_t* value = root + get16(root + 20);
    const uint8_t* end = root + get32(root + 4);
    if (value + 32 > end) return FAT_EIO;
    uint32_t block = get32(value + 8);
    if (block < 512 || block > INDEX_MAX) return FAT_EIO;
    const uint8_t* alloc = attribute(v, g_dir, A_INDEX_ALLOC, "$I30", 0);
    /* a huge folder whose index map spilled into another record */
    if (!alloc && (value[28] & 1) && attribute(v, g_dir, A_LIST, "", 0))
        return FAT_EKIND;
    if (!walk(v, value + 16, end, alloc, block, 0) && !g_count) return FAT_EIO;
    g_list_volume = v;
    g_list_record = record;
    return FAT_OK;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static void fill(fat_entry* out, const listed* from)
{
    copy(out->name, from->name, FAT_NAME_MAX);
    out->is_dir = from->is_dir;
    out->size = from->size;
    out->cluster = from->record;
}

int ntfs_lookup(ntfs_volume* v, const char* path, fat_entry* out)
{
    if (!v->mounted) return FAT_EIO;
    zero(out, sizeof(*out));
    out->is_dir = 1;
    out->cluster = 5;                   /* the root folder */
    while (*path == '/') path++;
    while (*path)
    {
        const char* end = path;
        while (*end && *end != '/') end++;
        if (!out->is_dir) return FAT_ENOENT;
        int r = load_folder(v, out->cluster);
        if (r != FAT_OK) return r;
        int found = 0;
        for (int i = 0; i < g_count && !found; i++)
        {
            const char* n = g_list[i].name;
            const char* p = path;
            while (p < end && *n && lower((uint8_t)*p) == lower((uint8_t)*n))
            { p++; n++; }
            if (p == end && !*n) { fill(out, &g_list[i]); found = 1; }
        }
        if (!found) return FAT_ENOENT;
        path = end;
        while (*path == '/') path++;
    }
    if (!out->is_dir)
    {
        data_info info;                 /* the index may hold an old size */
        if (data_open(v, out->cluster, &info) == FAT_OK)
            out->size = info.size > 0xFFFFFFFFu ? 0xFFFFFFFFu
                                                : (uint32_t)info.size;
    }
    return FAT_OK;
}

int ntfs_list(ntfs_volume* v, const char* dir, int index, fat_entry* out)
{
    fat_entry folder;
    int r = ntfs_lookup(v, dir, &folder);
    if (r != FAT_OK) return r;
    if (!folder.is_dir) return FAT_EKIND;
    r = load_folder(v, folder.cluster);
    if (r != FAT_OK) return r;
    if (index < 0 || index >= g_count) return 0;
    fill(out, &g_list[index]);
    return 1;
}

/* ---------- the volume --------------------------------------------------- */

int ntfs_is_boot_sector(const uint8_t* s)
{
    const char* id = "NTFS    ";
    for (int i = 0; i < 8; i++)
        if (s[3 + i] != (uint8_t)id[i]) return 0;
    return s[510] == 0x55 && s[511] == 0xAA;
}

uint64_t ntfs_free_clusters(ntfs_volume* v)
{
    static uint8_t map[8192];
    data_info info;

    if (v->free_known) return v->free_clusters;
    uint64_t used = 0, bytes = (v->clusters + 7) / 8;
    fat_entry bitmap;
    zero(&bitmap, sizeof(bitmap));
    bitmap.cluster = 6;                 /* $Bitmap */
    if (data_open(v, 6, &info) != FAT_OK || info.size < bytes) return 0;
    for (uint64_t at = 0; at < bytes; at += sizeof(map))
    {
        uint32_t n = bytes - at < sizeof(map) ? (uint32_t)(bytes - at)
                                              : (uint32_t)sizeof(map);
        if (ntfs_read(v, &bitmap, (uint32_t)at, map, n) != (long)n) return 0;
        for (uint32_t i = 0; i < n; i++)
            for (int bit = 0; bit < 8; bit++)
                if ((at + i) * 8 + bit < v->clusters)
                    used += (map[i] >> bit) & 1;
    }
    v->free_clusters = v->clusters - used;
    v->free_known = 1;
    return v->free_clusters;
}

int ntfs_mount(ntfs_volume* v, const fat_dev* dev, uint32_t start)
{
    uint8_t boot[512];

    g_list_volume = 0;
    zero(v, sizeof(*v));
    v->dev = *dev;
    v->start = start;
    if (!disk_read(v, 0, boot, 512) || !ntfs_is_boot_sector(boot)) return FAT_EIO;

    uint32_t sector = get16(boot + 11), spc = boot[13];
    if (spc > 128) spc = 1u << (256 - spc);
    if ((sector != 512 && sector != 1024 && sector != 2048 && sector != 4096) ||
        !spc || sector * (uint64_t)spc > 2097152u) return FAT_EKIND;
    v->cluster = sector * spc;
    v->clusters = get64(boot + 40) / spc;
    v->mft_lcn = get64(boot + 48);
    int8_t per = (int8_t)boot[64];
    v->record = per > 0 ? (uint32_t)per * v->cluster
                        : per > -13 ? 1u << -per : 0;
    if (v->record < 512 || v->record > NTFS_RECORD_MAX || !v->clusters)
        return FAT_EKIND;

    if (!disk_read(v, v->mft_lcn * v->cluster, v->mft0, v->record) ||
        !fixup(v->mft0, v->record, "FILE")) return FAT_EIO;
    v->mounted = 1;

    if (read_record(v, 3, g_rec))       /* $Volume */
    {
        const uint8_t* a = attribute(v, g_rec, A_VOLUME_NAME, "", 0);
        if (a && !a[8])
        {
            uint32_t n = get32(a + 16), off = get16(a + 20);
            if (off + n <= get32(a + 4))
                utf8_name(a + off, n / 2, v->label, sizeof(v->label));
        }
    }
    return FAT_OK;
}
