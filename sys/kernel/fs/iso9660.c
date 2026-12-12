#include "nwos_internal.h"

#define ISO_SECTOR_SIZE   2048u
#define ISO_MAX_NODES     2048
#define ISO_MAX_INPUTS    32
#define ISO_MAX_DEPTH     32
#define ISO_MAX_NAME      63
#define ISO_JOLIET_BYTES  64

typedef struct
{
    char name[MAX_FILENAME];
    char iso_name[16];
    unsigned char joliet_name[ISO_JOLIET_BYTES];
    int joliet_len;
    int is_dir;
    int fs_index;
    unsigned int size;
    int parent;
    int first_child;
    int next_sibling;
    unsigned int lba;
    unsigned int data_len;
    unsigned int joliet_lba;
    unsigned int joliet_data_len;
    unsigned int path_no;
} iso_node_t;

static int iso_strlen(const char* s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static void iso_copy(char* dst, const char* src, int cap)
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

static void iso_append(char* dst, const char* src, int cap)
{
    int n = iso_strlen(dst);
    int i = 0;
    if (!dst || !src || n >= cap - 1) return;
    while (src[i] && n + i < cap - 1)
    {
        dst[n + i] = src[i];
        i++;
    }
    dst[n + i] = '\0';
}

static char iso_upper(char c)
{
    if (c >= 'a' && c <= 'z') return (char)(c - 'a' + 'A');
    return c;
}

static int iso_equal_ci(const char* a, const char* b)
{
    while (*a && *b)
    {
        if (iso_upper(*a) != iso_upper(*b)) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void iso_zero(unsigned char* p, unsigned int n)
{
    for (unsigned int i = 0; i < n; i++) p[i] = 0;
}

static void iso_spaces(unsigned char* p, unsigned int n)
{
    for (unsigned int i = 0; i < n; i++) p[i] = ' ';
}

static void iso_put_u16le(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static void iso_put_u16be(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)((v >> 8) & 0xFF);
    p[1] = (unsigned char)(v & 0xFF);
}

static void iso_put_u32le(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

static void iso_put_u32be(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)((v >> 24) & 0xFF);
    p[1] = (unsigned char)((v >> 16) & 0xFF);
    p[2] = (unsigned char)((v >> 8) & 0xFF);
    p[3] = (unsigned char)(v & 0xFF);
}

static void iso_put_both16(unsigned char* p, unsigned int v)
{
    iso_put_u16le(p, v);
    iso_put_u16be(p + 2, v);
}

static void iso_put_both32(unsigned char* p, unsigned int v)
{
    iso_put_u32le(p, v);
    iso_put_u32be(p + 4, v);
}

static unsigned int iso_get_u32le(const unsigned char* p)
{
    return (unsigned int)p[0] |
           ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) |
           ((unsigned int)p[3] << 24);
}

static unsigned int iso_get_u32be(const unsigned char* p)
{
    return ((unsigned int)p[0] << 24) |
           ((unsigned int)p[1] << 16) |
           ((unsigned int)p[2] << 8) |
           (unsigned int)p[3];
}

static unsigned int iso_get_u16le(const unsigned char* p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static iso_node_t* iso_nodes;
static int iso_node_count;
static int iso_exclude_index;

static int iso_find_child(int parent, const char* name)
{
    for (int i = 0; i < fs_dir_cap; i++)
    {
        if (i == 0) continue;
        if (directory[i].used &&
            directory[i].parent == (uint16_t)parent &&
            strcmp(directory[i].name, name) == 0)
            return i;
    }
    return -1;
}

static int iso_lookup_path(const char* path, int* is_dir)
{
    char work[256];
    char dir_path[256];
    char leaf[MAX_FILENAME];
    int parent;
    int index;

    if (is_dir) *is_dir = 0;

    if (!path || path[0] == '\0' || strcmp(path, ".") == 0)
    {
        if (is_dir) *is_dir = 1;
        return current_dir;
    }

    if (strcmp(path, "/") == 0)
    {
        if (is_dir) *is_dir = 1;
        return 0;
    }

    iso_copy(work, path, (int)sizeof(work));

    int len = iso_strlen(work);
    while (len > 1 && work[len - 1] == '/')
    {
        work[len - 1] = '\0';
        len--;
    }

    if (work[0] == '\0')
    {
        if (is_dir) *is_dir = 1;
        return current_dir;
    }

    if (!fs_split_file_path(work, dir_path, (int)sizeof(dir_path), leaf))
    {
        parent = current_dir;
        index = iso_find_child(parent, work);

        if (index < 0)
        {
            index = fs_resolve_dir_path(work);
            if (index >= 0 && is_dir) *is_dir = 1;
        }
        else if (is_dir)
        {
            *is_dir = (directory[index].type == FS_TYPE_DIR);
        }

        return index;
    }

    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0) return -1;

    index = iso_find_child(parent, leaf);
    if (index < 0) return -1;

    if (is_dir) *is_dir = (directory[index].type == FS_TYPE_DIR);
    return index;
}

static int iso_add_node(int parent, const char* name, int is_dir,
                        int fs_index, unsigned int size)
{
    int node;

    if (iso_node_count >= ISO_MAX_NODES)
        return -1;

    node = iso_node_count++;
    iso_node_t* n = &iso_nodes[node];

    iso_zero((unsigned char*)n, (unsigned int)sizeof(*n));
    iso_copy(n->name, name, (int)sizeof(n->name));
    n->is_dir = is_dir;
    n->fs_index = fs_index;
    n->size = size;
    n->parent = parent;
    n->first_child = -1;
    n->next_sibling = -1;

    if (parent >= 0)
    {
        if (iso_nodes[parent].first_child < 0)
        {
            iso_nodes[parent].first_child = node;
        }
        else
        {
            int at = iso_nodes[parent].first_child;
            while (iso_nodes[at].next_sibling >= 0)
                at = iso_nodes[at].next_sibling;
            iso_nodes[at].next_sibling = node;
        }
    }

    return node;
}

static int iso_tree_has_fs_index(int fs_index)
{
    for (int i = 0; i < iso_node_count; i++)
    {
        if (iso_nodes[i].fs_index == fs_index)
            return 1;
    }
    return 0;
}

static void iso_scan_dir(int node, int fs_dir, int depth)
{
    if (depth > ISO_MAX_DEPTH) return;

    for (int i = 1; i < fs_dir_cap; i++)
    {
        if (!directory[i].used) continue;
        if (directory[i].parent != (uint16_t)fs_dir) continue;
        if (i == iso_exclude_index) continue;

        int child = iso_add_node(node, directory[i].name,
                                 directory[i].type == FS_TYPE_DIR,
                                 i, directory[i].size);

        if (child < 0) return;

        if (directory[i].type == FS_TYPE_DIR)
            iso_scan_dir(child, i, depth + 1);
    }
}

static void iso_split_833(const char* name, char* base, char* ext)
{
    int last_dot = -1;
    int len = iso_strlen(name);

    for (int i = 0; i < len; i++)
    {
        if (name[i] == '.') last_dot = i;
    }

    if (last_dot <= 0 || last_dot >= len - 1)
    {
        last_dot = len;
        ext[0] = '\0';
    }

    int bi = 0;
    for (int i = 0; i < last_dot && bi < 8; i++)
    {
        char c = iso_upper(name[i]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            base[bi++] = c;
        else
            base[bi++] = '_';
    }
    base[bi] = '\0';
    if (bi == 0)
    {
        base[0] = 'X';
        base[1] = '\0';
    }

    int ei = 0;
    if (last_dot < len)
    {
        for (int i = last_dot + 1; i < len && ei < 3; i++)
        {
            char c = iso_upper(name[i]);
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
                ext[ei++] = c;
            else
                ext[ei++] = '_';
        }
    }
    ext[ei] = '\0';
}

static int iso_name_exists(int parent, int self, const char* name)
{
    int child = (parent >= 0) ? iso_nodes[parent].first_child : -1;

    while (child >= 0)
    {
        if (child != self && strcmp(iso_nodes[child].iso_name, name) == 0)
            return 1;
        child = iso_nodes[child].next_sibling;
    }
    return 0;
}

static void iso_make_primary_name(int node)
{
    iso_node_t* n = &iso_nodes[node];
    char base[9];
    char ext[4];

    iso_split_833(n->name, base, ext);

    for (int attempt = 0; attempt < 100; attempt++)
    {
        char candidate[16];
        char suffix[5];
        int pos = 0;

        if (attempt == 0)
        {
            suffix[0] = '\0';
        }
        else if (attempt < 10)
        {
            suffix[0] = '~';
            suffix[1] = (char)('0' + attempt);
            suffix[2] = '\0';
        }
        else
        {
            suffix[0] = '~';
            suffix[1] = (char)('0' + (attempt / 10));
            suffix[2] = (char)('0' + (attempt % 10));
            suffix[3] = '\0';
        }

        int slen = iso_strlen(suffix);
        int blen = iso_strlen(base);
        if (blen + slen > 8) blen = 8 - slen;
        if (blen < 0) blen = 0;

        for (int i = 0; i < blen; i++) candidate[pos++] = base[i];
        for (int i = 0; i < slen; i++) candidate[pos++] = suffix[i];
        if (ext[0])
        {
            candidate[pos++] = '.';
            for (int i = 0; ext[i]; i++) candidate[pos++] = ext[i];
        }
        if (!n->is_dir)
        {
            candidate[pos++] = ';';
            candidate[pos++] = '1';
        }
        candidate[pos] = '\0';

        if (!iso_name_exists(n->parent, node, candidate))
        {
            iso_copy(n->iso_name, candidate, (int)sizeof(n->iso_name));
            return;
        }
    }

    /* Extremely unlikely: use a unique number. */
    iso_copy(n->iso_name, "NODE;1", (int)sizeof(n->iso_name));
}

static void iso_ascii_to_joliet(const char* text, unsigned char* out, int* out_len)
{
    int n = 0;

    for (int i = 0; text[i] && n + 2 <= ISO_JOLIET_BYTES; i++)
    {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c > 0x7E) c = '_';
        out[n++] = 0;
        out[n++] = c;
    }

    *out_len = n;
}

static void iso_make_joliet_name(int node)
{
    iso_node_t* n = &iso_nodes[node];
    char candidate[40];

    iso_copy(candidate, n->name, (int)sizeof(candidate));

    /* Keep names readable, but make collisions from truncation unique. */
    for (int attempt = 0; attempt < 100; attempt++)
    {
        char work[40];
        int len = iso_strlen(candidate);

        if (len > 31)
        {
            if (attempt == 0)
            {
                candidate[31] = '\0';
                len = 31;
            }
        }

        if (attempt > 0)
        {
            char suffix[5];
            int slen;
            suffix[0] = '~';
            if (attempt < 10)
            {
                suffix[1] = (char)('0' + attempt);
                suffix[2] = '\0';
            }
            else
            {
                suffix[1] = (char)('0' + (attempt / 10));
                suffix[2] = (char)('0' + (attempt % 10));
                suffix[3] = '\0';
            }
            slen = iso_strlen(suffix);
            int keep = 31 - slen;
            for (int i = 0; i < keep; i++) work[i] = candidate[i];
            for (int i = 0; i < slen; i++) work[keep + i] = suffix[i];
            work[keep + slen] = '\0';
        }
        else
        {
            iso_copy(work, candidate, (int)sizeof(work));
        }

        unsigned char bytes[ISO_JOLIET_BYTES];
        int blen;
        iso_ascii_to_joliet(work, bytes, &blen);

        int duplicate = 0;
        int child = (n->parent >= 0) ? iso_nodes[n->parent].first_child : -1;

        while (child >= 0)
        {
            if (child != node && iso_nodes[child].joliet_len == blen)
            {
                int same = 1;
                for (int i = 0; i < blen; i++)
                {
                    if (iso_nodes[child].joliet_name[i] != bytes[i])
                    {
                        same = 0;
                        break;
                    }
                }
                if (same) { duplicate = 1; break; }
            }
            child = iso_nodes[child].next_sibling;
        }

        if (!duplicate)
        {
            for (int i = 0; i < blen; i++) n->joliet_name[i] = bytes[i];
            n->joliet_len = blen;
            return;
        }
    }

    n->joliet_name[0] = 0;
    n->joliet_name[1] = 'X';
    n->joliet_len = 2;
}

static void iso_make_names(void)
{
    for (int i = 0; i < iso_node_count; i++)
    {
        iso_make_primary_name(i);
        iso_make_joliet_name(i);
    }
}

static unsigned int iso_record_size(int name_len)
{
    unsigned int len = 33u + (unsigned int)name_len;
    if (len & 1u) len++;
    return len;
}

static unsigned int iso_dir_data_size(int node, int joliet)
{
    unsigned int offset = 0;
    int child;

    offset += iso_record_size(1); /* . */
    offset += iso_record_size(1); /* .. */

    child = iso_nodes[node].first_child;

    while (child >= 0)
    {
        int name_len = joliet ? iso_nodes[child].joliet_len
                              : iso_strlen(iso_nodes[child].iso_name);
        unsigned int rec = iso_record_size(name_len);

        if ((offset % ISO_SECTOR_SIZE) + rec > ISO_SECTOR_SIZE)
            offset = ((offset / ISO_SECTOR_SIZE) + 1u) * ISO_SECTOR_SIZE;

        offset += rec;
        child = iso_nodes[child].next_sibling;
    }

    return ((offset + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE) *
           ISO_SECTOR_SIZE;
}

static unsigned int iso_path_entry_size(int name_len)
{
    unsigned int len = 8u + (unsigned int)name_len;
    if (len & 1u) len++;
    return len;
}

static void iso_date7(unsigned char* p)
{
    int day, month, year;
    int hour, minute, second;

    get_date(&day, &month, &year);
    get_time(&hour, &minute, &second);

    p[0] = (unsigned char)(year - 1900);
    p[1] = (unsigned char)month;
    p[2] = (unsigned char)day;
    p[3] = (unsigned char)hour;
    p[4] = (unsigned char)minute;
    p[5] = (unsigned char)second;
    p[6] = 0;
}

static void iso_date17(unsigned char* p)
{
    iso_date7(p);

    for (int i = 7; i < 17; i++)
        p[i] = 0;
}

static unsigned int iso_write_record(unsigned char* out, const unsigned char* name,
                                     int name_len, unsigned int lba,
                                     unsigned int size, int is_dir)
{
    unsigned int len = iso_record_size(name_len);
    unsigned char date[7];

    iso_zero(out, len);
    iso_date7(date);

    out[0] = (unsigned char)len;
    out[1] = 0;
    iso_put_both32(out + 2, lba);
    iso_put_both32(out + 10, size);
    for (int i = 0; i < 7; i++) out[18 + i] = date[i];
    out[25] = is_dir ? 0x02 : 0x00;
    out[26] = 0;
    out[27] = 0;
    iso_put_both16(out + 28, 1);
    out[32] = (unsigned char)name_len;
    for (int i = 0; i < name_len; i++) out[33 + i] = name[i];

    return len;
}

static int iso_write_dir(int out_index, int node, int joliet)
{
    unsigned char sector[ISO_SECTOR_SIZE];
    iso_node_t* n = &iso_nodes[node];
    unsigned int lba = joliet ? n->joliet_lba : n->lba;
    unsigned int total = joliet ? n->joliet_data_len : n->data_len;
    unsigned int offset = 0;
    unsigned int sector_no = 0;
    int child;

    if (total == 0 || (total % ISO_SECTOR_SIZE) != 0)
        return 0;

    iso_zero(sector, ISO_SECTOR_SIZE);

#define ISO_EMIT_RECORD(name_ptr, name_len, ext_lba, ext_size, is_dir_flag) \
    do { \
        unsigned int rec_len = iso_record_size(name_len); \
        if (offset + rec_len > ISO_SECTOR_SIZE) { \
            if (!fs_file_write_at(out_index, \
                    (lba + sector_no) * ISO_SECTOR_SIZE, \
                    sector, ISO_SECTOR_SIZE)) return 0; \
            sector_no++; \
            offset = 0; \
            iso_zero(sector, ISO_SECTOR_SIZE); \
        } \
        iso_write_record(sector + offset, (const unsigned char*)(name_ptr), \
                         (name_len), (ext_lba), (ext_size), (is_dir_flag)); \
        offset += rec_len; \
    } while (0)

    /* "." and ".." */
    {
        unsigned char dot_name[1] = { 0 };
        unsigned char dotdot_name[1] = { 1 };

        ISO_EMIT_RECORD(dot_name, 1, lba, total, 1);

        int parent = n->parent;
        unsigned int parent_lba = lba;
        unsigned int parent_size = total;

        if (parent >= 0)
        {
            parent_lba = joliet ? iso_nodes[parent].joliet_lba
                                : iso_nodes[parent].lba;
            parent_size = joliet ? iso_nodes[parent].joliet_data_len
                                 : iso_nodes[parent].data_len;
        }

        ISO_EMIT_RECORD(dotdot_name, 1, parent_lba, parent_size, 1);
    }

    child = n->first_child;
    while (child >= 0)
    {
        iso_node_t* c = &iso_nodes[child];

        if (joliet)
        {
            unsigned int clba = c->is_dir ? c->joliet_lba : c->lba;
            unsigned int csize = c->is_dir ? c->joliet_data_len : c->size;
            ISO_EMIT_RECORD(c->joliet_name, c->joliet_len, clba, csize,
                            c->is_dir);
        }
        else
        {
            ISO_EMIT_RECORD(c->iso_name, iso_strlen(c->iso_name),
                            c->lba, c->is_dir ? c->data_len : c->size,
                            c->is_dir);
        }

        child = c->next_sibling;
    }

#undef ISO_EMIT_RECORD

    if (offset > 0 || sector_no == 0)
    {
        if (!fs_file_write_at(out_index,
                (lba + sector_no) * ISO_SECTOR_SIZE,
                sector, ISO_SECTOR_SIZE))
            return 0;
        sector_no++;
    }

    while (sector_no < total / ISO_SECTOR_SIZE)
    {
        iso_zero(sector, ISO_SECTOR_SIZE);
        if (!fs_file_write_at(out_index,
                (lba + sector_no) * ISO_SECTOR_SIZE,
                sector, ISO_SECTOR_SIZE))
            return 0;
        sector_no++;
    }

    return 1;
}

static int iso_write_path_table(int out_index, unsigned int lba,
                                int joliet, int big_endian,
                                int* dir_order, int dir_count,
                                unsigned int table_bytes)
{
    unsigned int sectors = (table_bytes + ISO_SECTOR_SIZE - 1u) /
                           ISO_SECTOR_SIZE;
    unsigned int alloc = sectors * ISO_SECTOR_SIZE;
    unsigned char* table = (unsigned char*)fs_mem_alloc(alloc);
    unsigned int pos = 0;

    if (!table) return 0;
    iso_zero(table, alloc);

    for (int i = 0; i < dir_count; i++)
    {
        int node = dir_order[i];
        iso_node_t* n = &iso_nodes[node];
        int root = (i == 0);
        int name_len;
        unsigned int entry_len;
        unsigned int extent;
        unsigned int parent_no;

        if (joliet)
        {
            name_len = root ? 1 : n->joliet_len;
            extent = n->joliet_lba;
        }
        else
        {
            name_len = root ? 1 : iso_strlen(n->iso_name);
            extent = n->lba;
        }

        entry_len = iso_path_entry_size(name_len);
        if (pos + entry_len > alloc)
        {
            fs_mem_free(table, alloc);
            return 0;
        }

        table[pos + 0] = (unsigned char)name_len;
        table[pos + 1] = 0;

        if (big_endian)
            iso_put_u32be(table + pos + 2, extent);
        else
            iso_put_u32le(table + pos + 2, extent);

        parent_no = (n->parent >= 0) ?
            iso_nodes[n->parent].path_no : 1u;

        if (big_endian)
            iso_put_u16be(table + pos + 6, parent_no);
        else
            iso_put_u16le(table + pos + 6, parent_no);

        if (root)
        {
            table[pos + 8] = 0;
        }
        else if (joliet)
        {
            for (int k = 0; k < name_len; k++)
                table[pos + 8 + k] = n->joliet_name[k];
        }
        else
        {
            for (int k = 0; k < name_len; k++)
                table[pos + 8 + k] = (unsigned char)n->iso_name[k];
        }

        pos += entry_len;
    }

    int ok = 1;
    for (unsigned int s = 0; s < sectors; s++)
    {
        if (!fs_file_write_at(out_index,
                (lba + s) * ISO_SECTOR_SIZE,
                table + s * ISO_SECTOR_SIZE, ISO_SECTOR_SIZE))
        {
            ok = 0;
            break;
        }
    }

    fs_mem_free(table, alloc);
    return ok;
}

static void iso_descriptor_header(unsigned char* d, int type,
                                  const char* volume_id)
{
    iso_zero(d, ISO_SECTOR_SIZE);
    d[0] = (unsigned char)type;
    d[1] = 'C'; d[2] = 'D'; d[3] = '0'; d[4] = '0'; d[5] = '1';
    d[6] = 1;

    iso_spaces(d + 8, 32);
    iso_spaces(d + 40, 32);

    if (volume_id && volume_id[0])
    {
        int i = 0;
        while (volume_id[i] && i < 32) { d[40 + i] = (unsigned char)volume_id[i]; i++; }
    }
}

static void iso_write_pvd(unsigned char* d, unsigned int total_sectors,
                          unsigned int path_size, unsigned int path_l,
                          unsigned int path_m, unsigned int root_lba,
                          unsigned int root_size, const char* volume_id)
{
    iso_descriptor_header(d, 1, volume_id);

    iso_put_both32(d + 80, total_sectors);
    iso_put_both16(d + 120, 1);
    iso_put_both16(d + 124, 1);
    iso_put_both16(d + 128, ISO_SECTOR_SIZE);
    iso_put_both32(d + 132, path_size);
    iso_put_u32le(d + 140, path_l);
    iso_put_u32le(d + 144, 0);
    iso_put_u32be(d + 148, path_m);
    iso_put_u32be(d + 152, 0);

    {
        unsigned char root_name[1] = { 0 };
        iso_write_record(d + 156, root_name, 1, root_lba, root_size, 1);
    }

    iso_spaces(d + 190, 128);
    iso_spaces(d + 318, 128);
    iso_spaces(d + 446, 128);
    iso_spaces(d + 574, 128);
    iso_spaces(d + 702, 37);
    iso_spaces(d + 739, 37);
    iso_spaces(d + 776, 37);

    iso_date17(d + 813);
    iso_date17(d + 830);
    iso_date17(d + 847);
    iso_date17(d + 864);

    d[881] = 1;
}

static void iso_write_svd(unsigned char* d, unsigned int total_sectors,
                          unsigned int path_size, unsigned int path_l,
                          unsigned int path_m, unsigned int root_lba,
                          unsigned int root_size, const char* volume_id)
{
    iso_descriptor_header(d, 2, 0);

    /* Joliet level 3 escape sequence. */
    d[88] = '%';
    d[89] = '/';
    d[90] = 'E';
    for (int i = 91; i < 120; i++) d[i] = 0;

    if (volume_id && volume_id[0])
    {
        int n = 0;
        for (int i = 0; volume_id[i] && n + 2 <= 32; i++)
        {
            d[40 + n++] = 0;
            d[40 + n++] = (unsigned char)volume_id[i];
        }
    }

    iso_put_both32(d + 80, total_sectors);
    iso_put_both16(d + 120, 1);
    iso_put_both16(d + 124, 1);
    iso_put_both16(d + 128, ISO_SECTOR_SIZE);
    iso_put_both32(d + 132, path_size);
    iso_put_u32le(d + 140, path_l);
    iso_put_u32le(d + 144, 0);
    iso_put_u32be(d + 148, path_m);
    iso_put_u32be(d + 152, 0);

    {
        unsigned char root_name[1] = { 0 };
        iso_write_record(d + 156, root_name, 1, root_lba, root_size, 1);
    }

    iso_spaces(d + 190, 128);
    iso_spaces(d + 318, 128);
    iso_spaces(d + 446, 128);
    iso_spaces(d + 574, 128);
    iso_spaces(d + 702, 37);
    iso_spaces(d + 739, 37);
    iso_spaces(d + 776, 37);

    iso_date17(d + 813);
    iso_date17(d + 830);
    iso_date17(d + 847);
    iso_date17(d + 864);

    d[881] = 1;
}

static int iso_open_output(const char* path, int* out_index, int* out_new)
{
    char leaf[MAX_FILENAME];
    int parent;
    int index;
    uint16_t saved_dir;

    if (!path || path[0] == '\0') return 0;

    parent = fs_prepare_rootfs_path(path, leaf);
    if (parent < 0) return 0;

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;

    index = fs_find(leaf);

    if (index < 0)
    {
        int quiet = fs_quiet;
        fs_quiet = 1;
        fs_create(leaf);
        fs_quiet = quiet;
        index = fs_find(leaf);
        if (out_new) *out_new = 1;
    }
    else if (out_new)
    {
        *out_new = 0;
    }

    current_dir = saved_dir;

    if (index < 0 || directory[index].type != FS_TYPE_FILE)
        return 0;

    *out_index = index;
    return 1;
}

static int iso_write_zeros(int out_index, unsigned int offset,
                           unsigned int bytes)
{
    unsigned char zero[ISO_SECTOR_SIZE];

    iso_zero(zero, ISO_SECTOR_SIZE);

    while (bytes > 0)
    {
        unsigned int chunk = bytes > ISO_SECTOR_SIZE ? ISO_SECTOR_SIZE : bytes;

        if (!fs_file_write_at(out_index, offset, zero, chunk))
            return 0;

        offset += chunk;
        bytes -= chunk;
    }

    return 1;
}

static int iso_copy_file(int out_index, const iso_node_t* n)
{
    unsigned char buffer[ISO_SECTOR_SIZE];
    unsigned int offset = 0;
    unsigned int base = n->lba * ISO_SECTOR_SIZE;

    while (offset < n->size)
    {
        unsigned int chunk = n->size - offset;
        if (chunk > ISO_SECTOR_SIZE) chunk = ISO_SECTOR_SIZE;

        if (!fs_file_read(n->fs_index, offset, buffer, chunk))
            return 0;

        if (!fs_file_write_at(out_index, base + offset, buffer, chunk))
            return 0;

        if (chunk < ISO_SECTOR_SIZE &&
            !iso_write_zeros(out_index, base + offset + chunk,
                             ISO_SECTOR_SIZE - chunk))
            return 0;

        offset += chunk;
    }

    return 1;
}

int iso9660_create(const char* output_path,
                   const char* const* inputs, int input_count,
                   unsigned long long requested_bytes,
                   int verbose, int dry_run, iso_create_info_t* info)
{
    int output_index = -1;
    int output_new = 0;
    unsigned long long content_bytes = 0;
    unsigned int path_primary_size = 0;
    unsigned int path_joliet_size = 0;
    unsigned int path_primary_lba;
    unsigned int path_primary_m_lba;
    unsigned int path_joliet_lba;
    unsigned int path_joliet_m_lba;
    unsigned int next_sector;
    unsigned int min_sectors;
    unsigned int total_sectors;
    int dir_order[ISO_MAX_NODES];
    int dir_count = 0;
    int root;
    int ok = 1;
    unsigned char* descriptor = 0;
    fs_usage_t usage;

    if (info)
    {
        iso_zero((unsigned char*)info, (unsigned int)sizeof(*info));
    }

    if (!inputs || input_count <= 0 || input_count > ISO_MAX_INPUTS ||
        (!dry_run && (!output_path || output_path[0] == '\0')))
    {
        print_error("convert: no input files or invalid output.\n");
        return 0;
    }

    iso_nodes = (iso_node_t*)fs_mem_alloc(
        (unsigned long)ISO_MAX_NODES * sizeof(iso_node_t));
    if (!iso_nodes)
    {
        print_error("convert: not enough memory for the image tree.\n");
        return 0;
    }

    iso_node_count = 0;
    iso_exclude_index = -1;

    if (!dry_run)
    {
        if (!iso_open_output(output_path, &output_index, &output_new))
        {
            print_error("convert: cannot create output file: ");
            print_error(output_path);
            putchar_os('\n');
            fs_mem_free(iso_nodes,
                        (unsigned long)ISO_MAX_NODES * sizeof(iso_node_t));
            return 0;
        }

        /* Never archive the file we are about to overwrite. */
        iso_exclude_index = output_index;
    }

    root = iso_add_node(-1, "/", 1, current_dir, 0);
    if (root < 0) goto fail;

    for (int i = 0; i < input_count; i++)
    {
        int is_dir = 0;
        int fs_index = iso_lookup_path(inputs[i], &is_dir);

        if (fs_index < 0)
        {
            print_error("convert: input not found: ");
            print_error(inputs[i]);
            putchar_os('\n');
            goto fail;
        }

        if (iso_tree_has_fs_index(fs_index)) continue;

        if (is_dir && (input_count == 1 || strcmp(inputs[i], ".") == 0 ||
                       strcmp(inputs[i], "/") == 0 ||
                       fs_index == current_dir))
        {
            iso_scan_dir(root, fs_index, 0);
        }
        else
        {
            const char* name = inputs[i];
            const char* slash = 0;
            for (const char* p = name; *p; p++)
                if (*p == '/') slash = p;
            if (slash) name = slash + 1;

            char leaf[MAX_FILENAME];
            iso_copy(leaf, name, (int)sizeof(leaf));
            int len = iso_strlen(leaf);
            while (len > 1 && leaf[len - 1] == '/') leaf[--len] = '\0';
            if (leaf[0] == '\0') iso_copy(leaf, "root", (int)sizeof(leaf));

            int child = iso_add_node(root, leaf, is_dir, fs_index,
                                     directory[fs_index].size);
            if (child < 0) goto fail;
            if (is_dir) iso_scan_dir(child, fs_index, 1);
        }
    }

    if (iso_nodes[root].first_child < 0)
    {
        print_error("convert: the image has no files.\n");
        goto fail;
    }

    iso_make_names();

    {
        int queue[ISO_MAX_NODES];
        int head = 0;
        int tail = 0;

        queue[tail++] = root;
        while (head < tail)
        {
            int node = queue[head++];
            dir_order[dir_count] = node;
            iso_nodes[node].path_no = (unsigned int)(dir_count + 1);
            dir_count++;

            int child = iso_nodes[node].first_child;
            while (child >= 0)
            {
                if (iso_nodes[child].is_dir)
                    queue[tail++] = child;
                child = iso_nodes[child].next_sibling;
            }
        }
    }

    /* Compute directory data sizes and path-table sizes. */
    for (int i = 0; i < dir_count; i++)
    {
        int node = dir_order[i];
        iso_nodes[node].data_len = iso_dir_data_size(node, 0);
        iso_nodes[node].joliet_data_len = iso_dir_data_size(node, 1);

        {
            int name_len = (i == 0) ? 1 : iso_strlen(iso_nodes[node].iso_name);
            path_primary_size += iso_path_entry_size(name_len);
        }
        {
            int name_len = (i == 0) ? 1 : iso_nodes[node].joliet_len;
            path_joliet_size += iso_path_entry_size(name_len);
        }
    }

    /* File content total. */
    for (int i = 0; i < iso_node_count; i++)
    {
        if (!iso_nodes[i].is_dir)
        {
            content_bytes += iso_nodes[i].size;
            if (info) info->files++;
        }
        else if (i != root)
        {
            if (info) info->dirs++;
        }
    }

    /* Assign sectors: descriptors, path tables, primary dirs, Joliet dirs,
     * then file data. */
    next_sector = 19; /* 16 PVD, 17 SVD, 18 terminator */

    path_primary_lba = next_sector;
    next_sector += (path_primary_size + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE;
    path_primary_m_lba = next_sector;
    next_sector += (path_primary_size + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE;

    path_joliet_lba = next_sector;
    next_sector += (path_joliet_size + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE;
    path_joliet_m_lba = next_sector;
    next_sector += (path_joliet_size + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE;

    for (int i = 0; i < dir_count; i++)
    {
        int node = dir_order[i];
        iso_nodes[node].lba = next_sector;
        next_sector += iso_nodes[node].data_len / ISO_SECTOR_SIZE;
    }

    for (int i = 0; i < dir_count; i++)
    {
        int node = dir_order[i];
        iso_nodes[node].joliet_lba = next_sector;
        next_sector += iso_nodes[node].joliet_data_len / ISO_SECTOR_SIZE;
    }

    for (int i = 0; i < iso_node_count; i++)
    {
        if (iso_nodes[i].is_dir) continue;
        iso_nodes[i].lba = next_sector;
        next_sector += (iso_nodes[i].size + ISO_SECTOR_SIZE - 1u) /
                       ISO_SECTOR_SIZE;
    }

    min_sectors = next_sector;

    if (requested_bytes == 0)
        requested_bytes = (unsigned long long)min_sectors * ISO_SECTOR_SIZE;

    if (requested_bytes < (unsigned long long)min_sectors * ISO_SECTOR_SIZE)
        requested_bytes = (unsigned long long)min_sectors * ISO_SECTOR_SIZE;

    /* Round up to a whole sector. */
    requested_bytes = ((requested_bytes + ISO_SECTOR_SIZE - 1u) /
                       ISO_SECTOR_SIZE) * ISO_SECTOR_SIZE;

    if (requested_bytes > 0xFFFFFFFFULL)
    {
        print_error("convert: image is larger than the 4 GiB per-file limit.\n");
        goto fail;
    }

    total_sectors = (unsigned int)(requested_bytes / ISO_SECTOR_SIZE);

    if (!fs_usage_current(&usage))
    {
        print_error("convert: cannot read filesystem usage.\n");
        goto fail;
    }

    {
        unsigned long long old_size = output_new ? 0 :
            (unsigned long long)directory[output_index].size;
        unsigned long long available = usage.free_bytes + old_size;

        if (usage.capacity_bytes != 0 &&
            requested_bytes >= usage.capacity_bytes)
        {
            print_error("convert: refusing to fill the whole disk.\n");
            print("  image:    ");
            print_size_human(requested_bytes);
            print("  capacity: ");
            print_size_human(usage.capacity_bytes);
            putchar_os('\n');
            goto fail;
        }

        if (requested_bytes > available)
        {
            print_error("convert: not enough free space.\n");
            print("  needed: ");
            print_size_human(requested_bytes);
            print("  free:   ");
            print_size_human(available);
            putchar_os('\n');
            goto fail;
        }

        if (usage.capacity_bytes != 0 &&
            requested_bytes * 2ULL >= usage.capacity_bytes)
        {
            print_error("WARNING: the image will use at least 50% of the disk.\n");
            print("  image:    ");
            print_size_human(requested_bytes);
            print("  capacity: ");
            print_size_human(usage.capacity_bytes);
            putchar_os('\n');
        }

        if (info)
        {
            info->content_bytes = content_bytes;
            info->min_bytes = (unsigned long long)min_sectors * ISO_SECTOR_SIZE;
            info->total_bytes = requested_bytes;
            info->free_bytes = available;
            info->capacity_bytes = usage.capacity_bytes;
            info->total_sectors = total_sectors;
            info->joliet = 1;
        }
    }

    if (verbose)
    {
        print_title("\n=== CONVERT: ISO9660 ===\n");
        print("  files:       ");
        print_int(info ? info->files : 0);
        print("\n  directories: ");
        print_int(info ? info->dirs : 0);
        print("\n  content:     ");
        print_size_human(content_bytes);
        print("\n  minimum:     ");
        print_size_human((unsigned long long)min_sectors * ISO_SECTOR_SIZE);
        print("\n  output size: ");
        print_size_human(requested_bytes);
        print("\n  free after:  ");
        print_size_human(usage.free_bytes > requested_bytes ?
                         usage.free_bytes - requested_bytes : 0);
        putchar_os('\n');
    }

    if (dry_run)
    {
        if (info)
        {
            info->files = 0;
            info->dirs = 0;
            for (int i = 0; i < iso_node_count; i++)
            {
                if (iso_nodes[i].is_dir)
                {
                    if (i != root) info->dirs++;
                }
                else
                {
                    info->files++;
                }
            }
        }

        fs_mem_free(iso_nodes,
                    (unsigned long)ISO_MAX_NODES * sizeof(iso_node_t));
        iso_nodes = 0;
        return 1;
    }

    if (!fs_file_resize(output_index, (unsigned int)requested_bytes))
    {
        print_error("convert: cannot allocate the output file.\n");
        goto fail;
    }

    descriptor = (unsigned char*)fs_mem_alloc(ISO_SECTOR_SIZE);
    if (!descriptor)
    {
        print_error("convert: not enough memory for the volume descriptor.\n");
        goto fail;
    }

    /* System area. */
    if (!iso_write_zeros(output_index, 0, 16u * ISO_SECTOR_SIZE))
        goto write_fail;

    iso_write_pvd(descriptor, total_sectors, path_primary_size,
                  path_primary_lba, path_primary_m_lba,
                  iso_nodes[root].lba, iso_nodes[root].data_len, "NWOS");
    if (!fs_file_write_at(output_index, 16u * ISO_SECTOR_SIZE,
                          descriptor, ISO_SECTOR_SIZE))
        goto write_fail;

    iso_write_svd(descriptor, total_sectors, path_joliet_size,
                  path_joliet_lba, path_joliet_m_lba,
                  iso_nodes[root].joliet_lba, iso_nodes[root].joliet_data_len,
                  "NWOS");
    if (!fs_file_write_at(output_index, 17u * ISO_SECTOR_SIZE,
                          descriptor, ISO_SECTOR_SIZE))
        goto write_fail;

    iso_zero(descriptor, ISO_SECTOR_SIZE);
    descriptor[0] = 255;
    descriptor[1] = 'C'; descriptor[2] = 'D'; descriptor[3] = '0';
    descriptor[4] = '0'; descriptor[5] = '1';
    descriptor[6] = 1;
    if (!fs_file_write_at(output_index, 18u * ISO_SECTOR_SIZE,
                          descriptor, ISO_SECTOR_SIZE))
        goto write_fail;

    fs_mem_free(descriptor, ISO_SECTOR_SIZE);
    descriptor = 0;

    if (!iso_write_path_table(output_index, path_primary_lba, 0, 0,
                              dir_order, dir_count, path_primary_size))
        goto write_fail;
    if (!iso_write_path_table(output_index, path_primary_m_lba, 0, 1,
                              dir_order, dir_count, path_primary_size))
        goto write_fail;
    if (!iso_write_path_table(output_index, path_joliet_lba, 1, 0,
                              dir_order, dir_count, path_joliet_size))
        goto write_fail;
    if (!iso_write_path_table(output_index, path_joliet_m_lba, 1, 1,
                              dir_order, dir_count, path_joliet_size))
        goto write_fail;

    for (int i = 0; i < dir_count; i++)
    {
        if (!iso_write_dir(output_index, dir_order[i], 0))
            goto write_fail;
        if (!iso_write_dir(output_index, dir_order[i], 1))
            goto write_fail;
    }

    for (int i = 0; i < iso_node_count; i++)
    {
        if (iso_nodes[i].is_dir) continue;
        if (!iso_copy_file(output_index, &iso_nodes[i]))
            goto write_fail;
    }

    if (total_sectors > min_sectors)
    {
        if (!iso_write_zeros(output_index,
                             min_sectors * ISO_SECTOR_SIZE,
                             (total_sectors - min_sectors) * ISO_SECTOR_SIZE))
            goto write_fail;
    }

    fs_save_directory();

    if (info)
    {
        info->files = 0;
        info->dirs = 0;
        for (int i = 0; i < iso_node_count; i++)
        {
            if (iso_nodes[i].is_dir)
            {
                if (i != root) info->dirs++;
            }
            else
            {
                info->files++;
            }
        }
    }

    fs_mem_free(iso_nodes,
                (unsigned long)ISO_MAX_NODES * sizeof(iso_node_t));
    return 1;

write_fail:
    ok = 0;
    print_error("convert: write error while creating the image.\n");

fail:
    if (descriptor)
        fs_mem_free(descriptor, ISO_SECTOR_SIZE);

    if (output_new && output_index >= 0 && output_index < fs_dir_cap &&
        directory[output_index].used)
    {
        fs_file_release(output_index);
        fs_entry_clear(output_index);
        fs_save_directory();
    }

    if (iso_nodes)
        fs_mem_free(iso_nodes,
                    (unsigned long)ISO_MAX_NODES * sizeof(iso_node_t));
    iso_nodes = 0;
    (void)ok;
    return 0;
}

static int iso_read_sector(const iso9660_volume_t* vol,
                           unsigned int lba, unsigned char* out)
{
    if (!vol || !out) return 0;
    return fs_file_read(vol->file_index, lba * ISO_SECTOR_SIZE,
                        out, ISO_SECTOR_SIZE);
}

int iso9660_read_data(const iso9660_volume_t* vol, unsigned int lba,
                      unsigned int offset, unsigned char* out,
                      unsigned int length)
{
    unsigned long long absolute;

    if (!vol || !out || length == 0) return 0;

    absolute = (unsigned long long)lba * ISO_SECTOR_SIZE + offset;

    if (absolute > 0xFFFFFFFFULL) return 0;

    return fs_file_read(vol->file_index, (unsigned int)absolute,
                        out, length);
}

static int iso_entry_from_record(const iso9660_volume_t* vol,
                                 const unsigned char* rec,
                                 iso9660_entry_t* entry)
{
    unsigned int name_len;
    unsigned int lba;
    unsigned int size;
    int n = 0;

    if (!vol || !rec || !entry) return 0;

    name_len = rec[32];
    if (name_len == 0 || name_len > 222) return 0;

    lba = iso_get_u32le(rec + 2);
    size = iso_get_u32le(rec + 10);

    if (vol->joliet)
    {
        for (unsigned int i = 0; i + 1 < name_len && n < (int)sizeof(entry->name) - 1;
             i += 2)
        {
            unsigned char c = rec[33 + i + 1];
            if (rec[33 + i] != 0 || c == 0) break;
            if (c < 0x20 || c > 0x7E) c = '_';
            entry->name[n++] = (char)c;
        }
    }
    else
    {
        for (unsigned int i = 0; i < name_len && n < (int)sizeof(entry->name) - 1; i++)
        {
            unsigned char c = rec[33 + i];
            if (c == ';') break;
            if (c == 0) break;
            entry->name[n++] = (char)c;
        }
    }

    entry->name[n] = '\0';
    entry->is_dir = (rec[25] & 0x02) != 0;
    entry->lba = lba;
    entry->size = size;
    return n > 0;
}

int iso9660_open(const char* path, iso9660_volume_t* vol)
{
    unsigned char sector[ISO_SECTOR_SIZE];
    char dir_path[256];
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int index;
    unsigned int root_lba = 0;
    unsigned int root_size = 0;
    int joliet = 0;

    if (!path || !vol) return 0;

    iso_zero((unsigned char*)vol, (unsigned int)sizeof(*vol));

    if (!fs_split_file_path(path, dir_path, (int)sizeof(dir_path), leaf))
    {
        /* A bare file name has no directory part; fs_split_file_path leaves
         * its leaf output untouched in that case. */
        int n = 0;

        while (path[n] && path[n] != '/' && n < MAX_FILENAME - 1)
        {
            leaf[n] = path[n];
            n++;
        }

        leaf[n] = '\0';

        if (n == 0 || path[n] != '\0')
            return 0;

        parent = current_dir;
    }
    else
    {
        parent = fs_resolve_dir_path(dir_path);
        if (parent < 0) return 0;
    }

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    index = fs_find(leaf);
    current_dir = saved_dir;

    if (index < 0 || directory[index].type != FS_TYPE_FILE)
        return 0;

    vol->file_index = index;

    if (!iso_read_sector(vol, 16, sector)) return 0;
    if (!(sector[0] == 1 && sector[1] == 'C' && sector[2] == 'D' &&
          sector[3] == '0' && sector[4] == '0' && sector[5] == '1'))
        return 0;

    root_lba = iso_get_u32le(sector + 156 + 2);
    root_size = iso_get_u32le(sector + 156 + 10);

    /* Prefer Joliet when the next descriptor is a Supplementary Volume. */
    if (iso_read_sector(vol, 17, sector) &&
        sector[0] == 2 && sector[1] == 'C' && sector[2] == 'D' &&
        sector[3] == '0' && sector[4] == '0' && sector[5] == '1')
    {
        unsigned int jlba = iso_get_u32le(sector + 156 + 2);
        unsigned int jsize = iso_get_u32le(sector + 156 + 10);

        if (jlba != 0 && jsize != 0)
        {
            joliet = 1;
            root_lba = jlba;
            root_size = jsize;
        }
    }

    if (root_lba == 0 || root_size == 0)
        return 0;

    vol->joliet = joliet;
    vol->root_lba = root_lba;
    vol->root_size = root_size;
    return 1;
}

int iso9660_walk_dir(const iso9660_volume_t* vol,
                     unsigned int lba, unsigned int size,
                     int (*callback)(void* ctx, const iso9660_entry_t* entry),
                     void* ctx)
{
    unsigned char sector[ISO_SECTOR_SIZE];
    unsigned int sectors;
    int stop = 0;

    if (!vol || !callback) return 0;

    sectors = size / ISO_SECTOR_SIZE;

    for (unsigned int s = 0; s < sectors && !stop; s++)
    {
        if (!iso_read_sector(vol, lba + s, sector)) return 0;

        unsigned int offset = 0;

        while (offset < ISO_SECTOR_SIZE)
        {
            unsigned int rec_len = sector[offset];

            if (rec_len == 0)
                break;

            if (rec_len < 34 || offset + rec_len > ISO_SECTOR_SIZE)
                break;

            unsigned int name_len = sector[offset + 32];

            if (!(name_len == 1 &&
                  (sector[offset + 33] == 0 || sector[offset + 33] == 1)))
            {
                iso9660_entry_t entry;

                if (iso_entry_from_record(vol, sector + offset, &entry))
                {
                    int r = callback(ctx, &entry);
                    if (r != 0)
                    {
                        stop = 1;
                        break;
                    }
                }
            }

            offset += rec_len;
        }
    }

    return 1;
}
