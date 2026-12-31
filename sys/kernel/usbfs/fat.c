#include "fat.h"

#define END_MARK   0x0FFFFFF8u
#define ATTR_DIR   0x10
#define ATTR_LABEL 0x08
#define ATTR_LFN   0x0F
#define IO_SECTORS 64u

static uint8_t g_io[IO_SECTORS * 512u];

static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p)
{ return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16; }
static void put16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static void zero(void* p, uint32_t n) { uint8_t* b = p; while (n--) *b++ = 0; }
static void copy(void* d, const void* s, uint32_t n)
{ uint8_t* a = d; const uint8_t* b = s; while (n--) *a++ = *b++; }

static int rd(fat_volume* v, uint32_t lba, uint32_t n, void* out)
{ return v->dev.read(v->dev.ctx, lba, n, out); }
static int wr(fat_volume* v, uint32_t lba, uint32_t n, const void* in)
{ return v->dev.write(v->dev.ctx, lba, n, in); }

static int cache_flush(fat_volume* v)
{
    if (!v->cache_dirty) return 1;
    for (uint32_t i = 0; i < v->fats; i++)
        if (!wr(v, v->cache_lba + i * v->fat_sectors, 1, v->cache)) return 0;
    v->cache_dirty = 0;
    return 1;
}

static int cache_load(fat_volume* v, uint32_t lba)
{
    if (v->cache_valid && v->cache_lba == lba) return 1;
    if (!cache_flush(v)) return 0;
    v->cache_valid = 0;
    if (!rd(v, lba, 1, v->cache)) return 0;
    v->cache_lba = lba;
    v->cache_valid = 1;
    return 1;
}

static uint32_t fat_get(fat_volume* v, uint32_t c)
{
    uint32_t width = v->type == 32 ? 4 : 2, value;

    if (c < 2 || c >= v->clusters + 2) return END_MARK;
    if (!cache_load(v, v->fat_start + c * width / 512)) return END_MARK;
    if (width == 4)
        value = get32(v->cache + c * 4 % 512) & 0x0FFFFFFF;
    else
    {
        value = get16(v->cache + c * 2 % 512);
        if (value >= 0xFFF7) value |= 0x0FFF0000;
    }
    return value;
}

static int fat_set(fat_volume* v, uint32_t c, uint32_t value)
{
    uint32_t width = v->type == 32 ? 4 : 2;

    if (c < 2 || c >= v->clusters + 2) return 0;
    if (!cache_load(v, v->fat_start + c * width / 512)) return 0;
    if (width == 4)
    {
        uint8_t* p = v->cache + c * 4 % 512;
        put32(p, (get32(p) & 0xF0000000u) | (value & 0x0FFFFFFF));
    }
    else
        put16(v->cache + c * 2 % 512, value);
    v->cache_dirty = 1;
    return 1;
}

static int valid_cluster(const fat_volume* v, uint32_t c)
{ return c >= 2 && c < v->clusters + 2; }

static uint32_t cluster_lba(const fat_volume* v, uint32_t c)
{ return v->data_start + (c - 2) * v->per_cluster; }

static uint32_t take_cluster(fat_volume* v)
{
    for (uint32_t i = 0; i < v->clusters; i++)
    {
        uint32_t c = 2 + (v->next_free - 2 + i) % v->clusters;
        if (fat_get(v, c) == 0)
        {
            if (!fat_set(v, c, 0x0FFFFFFF)) return 0;
            v->next_free = c + 1;
            if (v->free_clusters) v->free_clusters--;
            return c;
        }
    }
    return 0;
}

static void free_chain(fat_volume* v, uint32_t c)
{
    for (uint32_t n = 0; valid_cluster(v, c) && n <= v->clusters; n++)
    {
        uint32_t next = fat_get(v, c);
        if (!fat_set(v, c, 0)) return;
        v->free_clusters++;
        c = next;
    }
}

static int sync_volume(fat_volume* v)
{
    if (!cache_flush(v)) return 0;
    if (v->fsinfo)
    {
        uint8_t s[512];
        if (rd(v, v->fsinfo, 1, s) && get32(s) == 0x41615252 &&
            get32(s + 484) == 0x61417272)
        {
            put32(s + 488, v->free_clusters);
            put32(s + 492, valid_cluster(v, v->next_free) ? v->next_free : 2);
            if (!wr(v, v->fsinfo, 1, s)) return 0;
        }
    }
    return 1;
}

static int try_volume(fat_volume* v, uint32_t start)
{
    uint8_t b[512];

    if (start >= v->dev.sectors || !rd(v, start, 1, b)) return 0;
    if (get16(b + 510) != 0xAA55 || (b[0] != 0xEB && b[0] != 0xE9)) return 0;

    uint32_t bytes = get16(b + 11), per = b[13], reserved = get16(b + 14);
    uint32_t fats = b[16], root_entries = get16(b + 17);
    uint32_t total = get16(b + 19) ? get16(b + 19) : get32(b + 32);
    uint32_t fat_sectors = get16(b + 22) ? get16(b + 22) : get32(b + 36);

    if (bytes != 512 || !per || (per & (per - 1)) || !reserved ||
        !fats || fats > 2 || !fat_sectors || !total) return 0;

    uint32_t root_sectors = (root_entries * 32 + 511) / 512;
    uint32_t overhead = reserved + fats * fat_sectors + root_sectors;
    if (total <= overhead || total > v->dev.sectors - start) return 0;
    uint32_t clusters = (total - overhead) / per;
    if (clusters < 4085) return 0;                  /* FAT12: floppies only */

    v->type = clusters < 65525 ? 16 : 32;
    v->start = start;
    v->per_cluster = per;
    v->fats = fats;
    v->fat_sectors = fat_sectors;
    v->fat_start = start + reserved;
    v->root_start = v->fat_start + fats * fat_sectors;
    v->root_sectors = root_sectors;
    v->data_start = v->root_start + root_sectors;
    v->clusters = clusters;
    v->root_cluster = v->type == 32 ? get32(b + 44) : 0;
    v->fsinfo = v->type == 32 && get16(b + 48) && get16(b + 48) < reserved
                ? start + get16(b + 48) : 0;
    if (fat_sectors < ((clusters + 2) * (v->type / 8) + 511) / 512) return 0;

    const uint8_t* label = b + (v->type == 32 ? 71 : 43);
    int n = 11;
    while (n && label[n - 1] == ' ') n--;
    for (int i = 0; i < n; i++)
        v->label[i] = label[i] >= 32 && label[i] < 127 ? (char)label[i] : '?';
    v->label[n] = '\0';
    if (n == 7 && v->label[0] == 'N' && v->label[1] == 'O' && v->label[3] == 'N')
        v->label[0] = '\0';
    return 1;
}

int fat_mount(fat_volume* v, const fat_dev* dev)
{
    uint8_t b[512];
    uint32_t starts[16];
    int n = 0;

    zero(v, sizeof(*v));
    v->dev = *dev;
    if (!rd(v, 0, 1, b)) return FAT_EIO;

    starts[n++] = 0;                                /* no partition table */
    if (get16(b + 510) == 0xAA55)
        for (int i = 0; i < 4; i++)
        {
            const uint8_t* p = b + 446 + i * 16;
            if (p[4] == 0xEE)                       /* GPT */
            {
                uint8_t h[512], e[512];
                if (!rd(v, 1, 1, h) || h[0] != 'E' || h[1] != 'F') continue;
                uint32_t table = get32(h + 72), count = get32(h + 80);
                uint32_t size = get32(h + 84);
                if (size < 128 || size > 512 || (size & (size - 1))) continue;
                for (uint32_t k = 0; k < count && k < 128 && n < 16; k++)
                {
                    if (k % (512 / size) == 0 &&
                        !rd(v, table + k / (512 / size), 1, e)) break;
                    const uint8_t* q = e + k % (512 / size) * size;
                    if (get32(q + 32)) starts[n++] = get32(q + 32);
                }
            }
            else if (p[4] && n < 16)
                starts[n++] = get32(p + 8);
        }

    for (int i = 0; i < n; i++)
    {
        if (!try_volume(v, starts[i])) continue;
        /* count the free space once */
        uint32_t width = v->type / 8, left = v->clusters + 2, at = 0;
        for (uint32_t s = 0; left && s < v->fat_sectors; s += IO_SECTORS)
        {
            uint32_t part = v->fat_sectors - s;
            if (part > IO_SECTORS) part = IO_SECTORS;
            if (!rd(v, v->fat_start + s, part, g_io)) { v->type = 0; return FAT_EIO; }
            for (uint32_t o = 0; o < part * 512 && left; o += width, at++, left--)
                if (at >= 2 && !(width == 4 ? get32(g_io + o) & 0x0FFFFFFF
                                            : get16(g_io + o)))
                    v->free_clusters++;
        }
        v->next_free = 2;
        return FAT_OK;
    }
    return FAT_ENOENT;
}
typedef struct {
    fat_volume* v;
    uint32_t cluster;
    uint32_t sector;
    uint32_t steps;
    uint32_t lba;
    uint8_t data[512];
} dir_cursor;

static int cursor_open(dir_cursor* d, fat_volume* v, uint32_t cluster)
{
    d->v = v;
    if (!cluster && v->type == 32) cluster = v->root_cluster;
    d->cluster = cluster;
    d->sector = 0;
    d->steps = 0;
    d->lba = cluster ? cluster_lba(v, cluster) : v->root_start;
    return rd(v, d->lba, 1, d->data);
}
static int cursor_next(dir_cursor* d)
{
    fat_volume* v = d->v;
    d->sector++;
    if (!d->cluster)
    {
        if (d->sector >= v->root_sectors) return 0;
    }
    else if (d->sector >= v->per_cluster)
    {
        uint32_t next = fat_get(v, d->cluster);
        if (!valid_cluster(v, next) || ++d->steps > v->clusters) return 0;
        d->cluster = next;
        d->sector = 0;
    }
    d->lba = (d->cluster ? cluster_lba(v, d->cluster) : v->root_start) + d->sector;
    return rd(v, d->lba, 1, d->data) ? 1 : FAT_EIO;
}

static const uint8_t lfn_at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

static uint8_t short_sum(const uint8_t* name)
{
    uint8_t s = 0;
    for (int i = 0; i < 11; i++) s = (uint8_t)(((s & 1) << 7) + (s >> 1) + name[i]);
    return s;
}

static int ucs_to_utf8(const uint16_t* in, char* out, int cap)
{
    int n = 0;
    for (int i = 0; i < 260 && in[i] && in[i] != 0xFFFF; i++)
    {
        uint16_t c = in[i];
        if (c < 0x80) { if (n + 1 >= cap) break; out[n++] = (char)c; }
        else if (c < 0x800)
        {
            if (n + 2 >= cap) break;
            out[n++] = (char)(0xC0 | c >> 6);
            out[n++] = (char)(0x80 | (c & 63));
        }
        else
        {
            if (n + 3 >= cap) break;
            out[n++] = (char)(0xE0 | c >> 12);
            out[n++] = (char)(0x80 | (c >> 6 & 63));
            out[n++] = (char)(0x80 | (c & 63));
        }
    }
    out[n] = '\0';
    return n;
}

static int utf8_to_ucs(const char* in, uint16_t* out, int cap)
{
    int n = 0;
    while (*in)
    {
        uint8_t c = (uint8_t)*in++;
        uint32_t u = c;
        int more = 0;
        if (c >= 0xF0) return -1;
        else if (c >= 0xE0) { u = c & 15; more = 2; }
        else if (c >= 0xC0) { u = c & 31; more = 1; }
        else if (c >= 0x80) return -1;
        while (more--)
        {
            if (((uint8_t)*in & 0xC0) != 0x80) return -1;
            u = u << 6 | ((uint8_t)*in++ & 63);
        }
        if (n >= cap) return -1;
        out[n++] = (uint16_t)u;
    }
    return n;
}

typedef struct {
    uint32_t lba, offset;
    uint32_t lfn_lba[21], lfn_off[21];
    int lfn_count;
} slot_pos;

typedef struct {
    dir_cursor d;
    uint32_t offset;
    int done;
} dir_iter;

static int iter_open(dir_iter* it, fat_volume* v, uint32_t cluster)
{
    it->offset = 0;
    it->done = 0;
    return cursor_open(&it->d, v, cluster);
}

static int iter_next(dir_iter* it, fat_entry* out, slot_pos* pos, char* short_name)
{
    uint16_t lfn[261];
    uint8_t sum = 0;
    int expect = 0, have = 0, count = 0;

    while (!it->done)
    {
        if (it->offset == 512)
        {
            int r = cursor_next(&it->d);
            if (r <= 0) { it->done = 1; return r; }
            it->offset = 0;
        }
        uint8_t* e = it->d.data + it->offset;
        uint32_t at = it->offset;
        it->offset += 32;

        if (e[0] == 0) { it->done = 1; return 0; }
        if (e[0] == 0xE5) { have = 0; count = 0; continue; }
        if ((e[11] & 0x3F) == ATTR_LFN)
        {
            int order = e[0] & 0x1F;
            if (e[0] & 0x40)
            {
                if (!order || order > 20) continue;
                zero(lfn, sizeof(lfn));
                expect = order; sum = e[13]; have = 0; count = 0;
            }
            if (!expect || order != expect || e[13] != sum)
            { expect = 0; have = 0; count = 0; continue; }
            for (int i = 0; i < 13; i++)
                lfn[(order - 1) * 13 + i] = get16(e + lfn_at[i]);
            if (pos) { pos->lfn_lba[count] = it->d.lba; pos->lfn_off[count] = at; }
            count++;
            expect--;
            if (!expect) have = 1;
            continue;
        }
        if (e[11] & ATTR_LABEL || e[0] == '.') { have = 0; count = 0; continue; }

        char plain[13];
        int n = 0;
        for (int i = 0; i < 8 && e[i] != ' '; i++)
        {
            char c = (char)(i == 0 && e[0] == 0x05 ? 0xE5 : e[i]);
            if (e[12] & 0x08 && c >= 'A' && c <= 'Z') c += 32;
            plain[n++] = (uint8_t)c < 127 ? c : '_';
        }
        if (e[8] != ' ')
        {
            plain[n++] = '.';
            for (int i = 8; i < 11 && e[i] != ' '; i++)
            {
                char c = (char)e[i];
                if (e[12] & 0x10 && c >= 'A' && c <= 'Z') c += 32;
                plain[n++] = (uint8_t)c < 127 ? c : '_';
            }
        }
        plain[n] = '\0';

        if (have && short_sum(e) == sum) ucs_to_utf8(lfn, out->name, FAT_NAME_MAX);
        else { copy(out->name, plain, (uint32_t)n + 1); count = 0; }
        if (short_name) copy(short_name, e, 11);
        out->is_dir = (e[11] & ATTR_DIR) != 0;
        out->size = out->is_dir ? 0 : get32(e + 28);
        out->cluster = (uint32_t)get16(e + 26) |
                       (it->d.v->type == 32 ? (uint32_t)get16(e + 20) << 16 : 0);
        if (pos) { pos->lba = it->d.lba; pos->offset = at; pos->lfn_count = count; }
        return 1;
    }
    return 0;
}

static int same_name(const char* a, const char* b, int b_len)
{
    int i = 0;
    for (; i < b_len; i++)
    {
        char x = a[i], y = b[i];
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (!x || x != y) return 0;
    }
    return a[i] == '\0';
}

static int find_in(fat_volume* v, uint32_t dir, const char* name, int len,
                   fat_entry* out, slot_pos* pos)
{
    static dir_iter it;
    if (!iter_open(&it, v, dir)) return FAT_EIO;
    for (;;)
    {
        int r = iter_next(&it, out, pos, 0);
        if (r <= 0) return r < 0 ? r : FAT_ENOENT;
        if (same_name(out->name, name, len)) return FAT_OK;
    }
}

int fat_lookup(fat_volume* v, const char* path, fat_entry* out)
{
    zero(out, sizeof(*out));
    out->is_dir = 1;                    /* the root: cluster 0 */
    while (*path)
    {
        while (*path == '/') path++;
        if (!*path) break;
        int n = 0;
        while (path[n] && path[n] != '/') n++;
        if (!out->is_dir) return FAT_ENOENT;
        int r = find_in(v, out->cluster, path, n, out, 0);
        if (r != FAT_OK) return r;
        path += n;
    }
    return FAT_OK;
}

int fat_list(fat_volume* v, const char* dir, int index, fat_entry* out)
{
    static dir_iter it;
    fat_entry folder;
    int r = fat_lookup(v, dir, &folder);

    if (r != FAT_OK) return r;
    if (!folder.is_dir) return FAT_EKIND;
    if (!iter_open(&it, v, folder.cluster)) return FAT_EIO;
    for (;;)
    {
        r = iter_next(&it, out, 0, 0);
        if (r <= 0) return r;
        if (index-- == 0) return 1;
    }
}

long fat_read(fat_volume* v, const fat_entry* file, uint32_t offset,
              void* buffer, uint32_t length)
{
    uint8_t* out = buffer;
    uint32_t cluster_bytes = v->per_cluster * 512, c = file->cluster;
    uint32_t done = 0, steps = 0;

    if (file->is_dir) return FAT_EKIND;
    if (offset >= file->size) return 0;
    if (length > file->size - offset) length = file->size - offset;

    for (uint32_t skip = offset / cluster_bytes; skip; skip--)
    {
        c = fat_get(v, c);
        if (++steps > v->clusters) return FAT_EIO;
    }
    offset %= cluster_bytes;

    while (done < length)
    {
        if (!valid_cluster(v, c) || ++steps > v->clusters) return FAT_EIO;
        /* take neighbouring clusters in one transfer */
        uint32_t run = 1;
        while ((run + 1) * v->per_cluster <= IO_SECTORS &&
               run * cluster_bytes < offset + (length - done) &&
               fat_get(v, c + run - 1) == c + run)
            run++;
        uint32_t first = offset / 512;
        while (first < run * v->per_cluster && done < length)
        {
            uint32_t n = run * v->per_cluster - first;
            if (n > IO_SECTORS) n = IO_SECTORS;
            uint32_t skip = offset % 512;
            uint32_t need = (skip + (length - done) + 511) / 512;
            if (n > need) n = need;
            if (!rd(v, cluster_lba(v, c) + first, n, g_io)) return FAT_EIO;
            uint32_t part = n * 512 - skip;
            if (part > length - done) part = length - done;
            copy(out + done, g_io + skip, part);
            done += part;
            first += n;
            offset = 0;
        }
        c = fat_get(v, c + run - 1);
    }
    return (long)done;
}

/* ---------- writing ------------------------------------------------------ */

static int split_path(const char* path, char* dir, char* leaf)
{
    int n = 0, slash = -1;
    while (path[n]) { if (path[n] == '/') slash = n; n++; }
    int len = n - slash - 1;
    if (len <= 0 || len >= FAT_NAME_MAX || slash >= 255) return 0;
    copy(leaf, path + slash + 1, (uint32_t)len + 1);
    if (slash <= 0) { dir[0] = '/'; dir[1] = '\0'; }
    else { copy(dir, path, (uint32_t)slash); dir[slash] = '\0'; }
    return 1;
}

static int name_ok(const char* s)
{
    int n = 0;
    if (s[0] == '.' && (!s[1] || (s[1] == '.' && !s[2]))) return 0;
    for (; s[n]; n++)
    {
        char c = s[n];
        if ((uint8_t)c < 32 || c == '"' || c == '*' || c == '/' || c == ':' ||
            c == '<' || c == '>' || c == '?' || c == '\\' || c == '|') return 0;
    }
    return n && s[n - 1] != ' ' && s[n - 1] != '.';
}

static int short_char(char c)
{
    if (c >= 'a' && c <= 'z') return c - 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
        return c;
    return 0;
}

static int short_taken(fat_volume* v, uint32_t dir, const uint8_t* name)
{
    static dir_iter it;
    fat_entry e;
    char other[11];
    if (!iter_open(&it, v, dir)) return 1;
    while (iter_next(&it, &e, 0, other) > 0)
    {
        int i = 0;
        while (i < 11 && (uint8_t)other[i] == name[i]) i++;
        if (i == 11) return 1;
    }
    return 0;
}

/* The unique 8.3 alias that goes with a long name. */
static int make_short(fat_volume* v, uint32_t dir, const char* name, uint8_t* out)
{
    int len = 0, dot = -1;
    while (name[len]) { if (name[len] == '.') dot = len; len++; }
    if (dot == 0) dot = -1;
    int base_len = dot < 0 ? len : dot;

    for (int i = 0; i < 11; i++) out[i] = ' ';
    int b = 0, x = 0;
    for (int i = 0; i < base_len && b < 8; i++)
        if (short_char(name[i])) out[b++] = (uint8_t)short_char(name[i]);
    if (!b) out[b++] = 'F';
    for (int i = dot + 1; dot >= 0 && i < len && x < 3; i++)
        if (short_char(name[i])) out[8 + x++] = (uint8_t)short_char(name[i]);

    for (int n = 1; n < 10000; n++)
    {
        uint8_t trial[11];
        char digits[6];
        int d = 0;
        copy(trial, out, 11);
        for (int k = n; k; k /= 10) digits[d++] = (char)('0' + k % 10);
        int at = b < 7 - d ? b : 7 - d;
        trial[at++] = '~';
        while (d) trial[at++] = (uint8_t)digits[--d];
        while (at < 8) trial[at++] = ' ';
        if (!short_taken(v, dir, trial)) { copy(out, trial, 11); return 1; }
    }
    return 0;
}

/* Find `need` free slots in a row, growing the folder if it is full. */
static int find_slots(fat_volume* v, uint32_t dir, int need,
                      uint32_t* lba, uint32_t* off)
{
    static dir_cursor d;
    int run = 0;

    if (!cursor_open(&d, v, dir)) return FAT_EIO;
    for (;;)
    {
        for (uint32_t o = 0; o < 512; o += 32)
        {
            if (d.data[o] == 0 || d.data[o] == 0xE5)
            {
                lba[run] = d.lba; off[run] = o;
                if (++run == need) return FAT_OK;
            }
            else run = 0;
        }
        uint32_t last = d.cluster;
        int r = cursor_next(&d);
        if (r < 0) return r;
        if (r == 0)
        {
            if (!last) return FAT_EFULL;            /* FAT16 root */
            uint32_t c = take_cluster(v);
            if (!c) return FAT_EFULL;
            zero(g_io, 512);
            for (uint32_t i = 0; i < v->per_cluster; i++)
                if (!wr(v, cluster_lba(v, c) + i, 1, g_io)) return FAT_EIO;
            if (!fat_set(v, last, c)) return FAT_EIO;
            d.cluster = c;
            d.sector = 0;
            d.lba = cluster_lba(v, c);
            zero(d.data, 512);
        }
    }
}

static int patch(fat_volume* v, uint32_t lba, uint32_t off, const uint8_t* e, int n)
{
    uint8_t s[512];
    if (!rd(v, lba, 1, s)) return 0;
    copy(s + off, e, (uint32_t)n);
    return wr(v, lba, 1, s);
}

static void fill_entry(fat_volume* v, uint8_t* e, const uint8_t* name, int attr,
                       uint32_t cluster, uint32_t size)
{
    zero(e, 32);
    copy(e, name, 11);
    e[11] = (uint8_t)attr;
    put16(e + 16, 0x5D3D);                      /* 2026-09-29: no clock here */
    put16(e + 18, 0x5D3D);
    put16(e + 24, 0x5D3D);
    put16(e + 26, cluster);
    if (v->type == 32) put16(e + 20, cluster >> 16);
    put32(e + 28, size);
}

/* Add a new name (long entries plus the 8.3 one) to a folder. */
static int add_entry(fat_volume* v, uint32_t dir, const char* name, int attr,
                     uint32_t cluster, uint32_t size)
{
    uint16_t wide[256];
    uint32_t lba[21], off[21];
    uint8_t alias[11], e[32];
    int len = utf8_to_ucs(name, wide, 120);

    if (len <= 0 || !name_ok(name)) return FAT_ENAME;
    if (!make_short(v, dir, name, alias)) return FAT_EFULL;
    int longs = (len + 12) / 13;
    int r = find_slots(v, dir, longs + 1, lba, off);
    if (r != FAT_OK) return r;

    uint8_t sum = short_sum(alias);
    for (int i = 0; i < longs; i++)
    {
        int order = longs - i;
        zero(e, 32);
        e[0] = (uint8_t)(order | (i == 0 ? 0x40 : 0));
        e[11] = ATTR_LFN;
        e[13] = sum;
        for (int k = 0; k < 13; k++)
        {
            int at = (order - 1) * 13 + k;
            put16(e + lfn_at[k], at < len ? wide[at] : at == len ? 0 : 0xFFFF);
        }
        if (!patch(v, lba[i], off[i], e, 32)) return FAT_EIO;
    }
    fill_entry(v, e, alias, attr, cluster, size);
    return patch(v, lba[longs], off[longs], e, 32) ? FAT_OK : FAT_EIO;
}

/* Put `size` bytes into a fresh cluster chain. */
static int write_chain(fat_volume* v, const uint8_t* data, uint32_t size,
                       uint32_t* first_out)
{
    uint32_t cluster_bytes = v->per_cluster * 512, done = 0;
    uint32_t first = 0, last = 0;

    if (size / cluster_bytes >= v->free_clusters) return FAT_EFULL;
    while (done < size)
    {
        uint32_t c = take_cluster(v);
        if (!c) { free_chain(v, first); return FAT_EFULL; }
        if (!first) first = c;
        else if (!fat_set(v, last, c)) return FAT_EIO;
        last = c;
        for (uint32_t s = 0; s < v->per_cluster && done < size; )
        {
            uint32_t n = v->per_cluster - s;
            if (n > IO_SECTORS) n = IO_SECTORS;
            uint32_t need = (size - done + 511) / 512;
            if (n > need) n = need;
            uint32_t part = size - done < n * 512 ? size - done : n * 512;
            zero(g_io + part, n * 512 - part);
            copy(g_io, data + done, part);
            if (!wr(v, cluster_lba(v, c) + s, n, g_io))
            { free_chain(v, first); return FAT_EIO; }
            done += part;
            s += n;
        }
    }
    *first_out = first;
    return FAT_OK;
}

int fat_write_file(fat_volume* v, const char* path, const void* data, uint32_t size)
{
    char dir[256], leaf[FAT_NAME_MAX];
    fat_entry folder, old;
    static slot_pos pos;
    uint32_t first = 0;
    int r;

    if (!split_path(path, dir, leaf) || !name_ok(leaf)) return FAT_ENAME;
    r = fat_lookup(v, dir, &folder);
    if (r != FAT_OK) return r;
    if (!folder.is_dir) return FAT_EKIND;

    int length = 0;
    while (leaf[length]) length++;
    r = find_in(v, folder.cluster, leaf, length, &old, &pos);
    if (r == FAT_EIO) return r;
    int exists = r == FAT_OK;
    if (exists && old.is_dir) return FAT_EKIND;

    r = write_chain(v, data, size, &first);     /* old data stays until done */
    if (r != FAT_OK) { sync_volume(v); return r; }
    if (!cache_flush(v)) return FAT_EIO;

    if (exists)
    {
        uint8_t s[512];
        if (!rd(v, pos.lba, 1, s)) return FAT_EIO;
        uint8_t* e = s + pos.offset;
        put16(e + 26, first);
        if (v->type == 32) put16(e + 20, first >> 16);
        put32(e + 28, size);
        if (!wr(v, pos.lba, 1, s)) return FAT_EIO;
        free_chain(v, old.cluster);
    }
    else
    {
        r = add_entry(v, folder.cluster, leaf, 0x20, first, size);
        if (r != FAT_OK) free_chain(v, first);
    }
    if (!sync_volume(v)) return FAT_EIO;
    return r == FAT_ENOENT ? FAT_OK : r;
}

int fat_mkdir(fat_volume* v, const char* path)
{
    char dir[256], leaf[FAT_NAME_MAX];
    fat_entry folder, old;
    uint8_t dots[11], e[32];
    int r;

    if (!split_path(path, dir, leaf) || !name_ok(leaf)) return FAT_ENAME;
    r = fat_lookup(v, dir, &folder);
    if (r != FAT_OK) return r;
    if (!folder.is_dir) return FAT_EKIND;
    if (fat_lookup(v, path, &old) == FAT_OK) return old.is_dir ? FAT_OK : FAT_EKIND;

    uint32_t c = take_cluster(v);
    if (!c) return FAT_EFULL;
    zero(g_io, 512);
    for (uint32_t i = 1; i < v->per_cluster; i++)
        if (!wr(v, cluster_lba(v, c) + i, 1, g_io)) return FAT_EIO;
    for (int i = 0; i < 11; i++) dots[i] = ' ';
    dots[0] = '.';
    fill_entry(v, e, dots, ATTR_DIR, c, 0);
    copy(g_io, e, 32);
    dots[1] = '.';
    fill_entry(v, e, dots, ATTR_DIR,
               folder.cluster == v->root_cluster ? 0 : folder.cluster, 0);
    copy(g_io + 32, e, 32);
    if (!wr(v, cluster_lba(v, c), 1, g_io)) return FAT_EIO;

    r = add_entry(v, folder.cluster, leaf, ATTR_DIR, c, 0);
    if (r != FAT_OK) free_chain(v, c);
    if (!sync_volume(v)) return FAT_EIO;
    return r;
}

int fat_remove(fat_volume* v, const char* path)
{
    char dir[256], leaf[FAT_NAME_MAX];
    fat_entry folder, old;
    static slot_pos pos;
    uint8_t gone = 0xE5;

    if (!split_path(path, dir, leaf)) return FAT_ENAME;
    int r = fat_lookup(v, dir, &folder);
    if (r != FAT_OK) return r;
    int length = 0;
    while (leaf[length]) length++;
    r = find_in(v, folder.cluster, leaf, length, &old, &pos);
    if (r != FAT_OK) return r;
    if (old.is_dir) return FAT_EKIND;

    if (!patch(v, pos.lba, pos.offset, &gone, 1)) return FAT_EIO;
    for (int i = 0; i < pos.lfn_count; i++)
        if (!patch(v, pos.lfn_lba[i], pos.lfn_off[i], &gone, 1)) return FAT_EIO;
    free_chain(v, old.cluster);
    return sync_volume(v) ? FAT_OK : FAT_EIO;
}

const char* fat_error(int code)
{
    switch (code)
    {
        case FAT_OK: return "ok";
        case FAT_EIO: return "the drive did not answer";
        case FAT_ENOENT: return "not found";
        case FAT_EFULL: return "not enough free space";
        case FAT_ENAME: return "bad file name";
        case FAT_EKIND: return "that is a folder (or not a folder)";
        default: return "error";
    }
}
