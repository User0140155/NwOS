#include "img_decoder.h"
#include "../memory/pmm.h"

void* memcpy(void* dst, const void* src, unsigned int n);
void* memset(void* dst, int value, unsigned int n);

/* Pictures up to 2048x2048 are read. The working memory (about 40 MB at
 * that size) is taken only while one picture is being decoded. */
#define NW_INPUT_MAX   2048u
#define NW_INPUT_PIXELS (NW_INPUT_MAX * NW_INPUT_MAX)
#define NW_WORK_SIZE   (NW_INPUT_MAX * 4u * NW_INPUT_MAX + 4096u)
#define NW_COMP_SIZE   (4096u * 1024u)
#define NW_PLANE_SIZE  (NW_INPUT_PIXELS)
#define NW_MAX_CHANNELS 4u

static unsigned char* s_work;
static unsigned char* s_comp;
static uint16_t* s_full;
static unsigned char* s_planes;

static unsigned short nw_rgb565(int r, int g, int b)
{
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (unsigned short)(((r & 0xF8) << 8) |
                            ((g & 0xFC) << 3) |
                            ((b & 0xF8) >> 3));
}

static void nw_image_scale_out(const uint16_t* src, unsigned int sw,
                               unsigned int sh, uint16_t* out,
                               unsigned int capacity,
                               unsigned int* width, unsigned int* height)
{
    unsigned int div = 1;
    unsigned int ow, oh;

    while ((sw / div) * (sh / div) > capacity && div < sw && div < sh) div++;

    ow = sw / div;
    oh = sh / div;
    if (ow == 0) ow = 1;
    if (oh == 0) oh = 1;

    for (unsigned int y = 0; y < oh; y++)
    {
        unsigned int sy = y * sh / oh;
        for (unsigned int x = 0; x < ow; x++)
        {
            unsigned int sx = x * sw / ow;
            out[y * ow + x] = src[sy * sw + sx];
        }
    }

    *width = ow;
    *height = oh;
}

typedef struct {
    const unsigned char* data;
    unsigned int size;
    unsigned int pos;
    unsigned int bits;
    int count;
} bitstream_t;

typedef struct {
    int count[17];
    int first[17];
    int offset[17];
    unsigned short symbols[288];
} huffman_t;

static int nw_bit_get(bitstream_t* bs)
{
    int value;

    if (bs->count == 0)
    {
        if (bs->pos >= bs->size) return -1;
        bs->bits = bs->data[bs->pos++];
        bs->count = 8;
    }

    value = (int)(bs->bits & 1u);
    bs->bits >>= 1;
    bs->count--;
    return value;
}

static int nw_bit_get_bits(bitstream_t* bs, int n)
{
    int value = 0;

    for (int i = 0; i < n; i++)
    {
        int bit = nw_bit_get(bs);
        if (bit < 0) return -1;
        value |= bit << i;
    }
    return value;
}

static int nw_huffman_build(huffman_t* h, const unsigned char* lengths, int n)
{
    int counts[17];
    int used[17];
    int code = 0;
    int offset = 0;

    memset(h, 0, sizeof(*h));
    memset(counts, 0, sizeof(counts));
    memset(used, 0, sizeof(used));

    for (int i = 0; i < n; i++)
    {
        if (lengths[i] > 16) return -1;
        counts[lengths[i]]++;
    }

    for (int len = 1; len <= 16; len++)
    {
        h->first[len] = code;
        code = (code + counts[len]) << 1;
    }

    for (int len = 1; len <= 16; len++)
    {
        h->offset[len] = offset;
        h->count[len] = counts[len];
        offset += counts[len];
    }

    if (offset > 288) return -1;

    for (int sym = 0; sym < n; sym++)
    {
        int len = lengths[sym];
        if (len > 0)
            h->symbols[h->offset[len] + used[len]++] = (unsigned short)sym;
    }

    return 0;
}

/* Huffman codes arrive most-significant bit first. */
static int nw_huffman_decode(bitstream_t* bs, const huffman_t* h)
{
    int code = 0;

    for (int len = 1; len <= 16; len++)
    {
        int bit = nw_bit_get(bs);
        int index;

        if (bit < 0) return -1;
        code = (code << 1) | bit;
        index = code - h->first[len];

        if (index >= 0 && index < h->count[len])
            return h->symbols[h->offset[len] + index];
    }

    return -1;
}

static const unsigned short nw_len_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const unsigned char nw_len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const unsigned short nw_dist_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
    6145, 8193, 12289, 16385, 24577
};
static const unsigned char nw_dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static int nw_inflate(const unsigned char* src, unsigned int src_size,
                      unsigned char* dst, unsigned int dst_cap,
                      unsigned int* dst_size)
{
    bitstream_t bs;
    huffman_t lit, dist;
    unsigned int out = 0;
    int last = 0;

    bs.data = src;
    bs.size = src_size;
    bs.pos = 0;
    bs.bits = 0;
    bs.count = 0;

    while (!last)
    {
        int type;

        last = nw_bit_get(&bs);
        type = nw_bit_get_bits(&bs, 2);

        if (last < 0 || type < 0) return -1;

        if (type == 0)
        {
            unsigned int len, nlen;

            bs.count = 0;
            bs.bits = 0;

            if (bs.pos + 4 > bs.size) return -1;
            len = (unsigned int)src[bs.pos] |
                  ((unsigned int)src[bs.pos + 1] << 8);
            nlen = (unsigned int)src[bs.pos + 2] |
                   ((unsigned int)src[bs.pos + 3] << 8);
            bs.pos += 4;

            if ((len ^ 0xFFFFu) != nlen) return -1;
            if (len > dst_cap - out) return -1;
            if (bs.pos + len > bs.size) return -1;

            memcpy(dst + out, src + bs.pos, len);
            bs.pos += len;
            out += len;
        }
        else if (type == 1 || type == 2)
        {
            if (type == 1)
            {
                unsigned char lengths[288];
                unsigned char dlengths[30];

                for (int i = 0; i < 144; i++) lengths[i] = 8;
                for (int i = 144; i < 256; i++) lengths[i] = 9;
                for (int i = 256; i < 280; i++) lengths[i] = 7;
                for (int i = 280; i < 288; i++) lengths[i] = 8;
                memset(dlengths, 5, sizeof(dlengths));

                if (nw_huffman_build(&lit, lengths, 288) != 0) return -1;
                if (nw_huffman_build(&dist, dlengths, 30) != 0) return -1;
            }
            else
            {
                static const unsigned char order[19] = {
                    16, 17, 18, 0, 8, 7, 9, 6, 10, 5,
                    11, 4, 12, 3, 13, 2, 14, 1, 15
                };
                unsigned char clengths[19];
                unsigned char lengths[288 + 30];
                huffman_t code_tree;
                int hlit, hdist, hclen, total;

                hlit = nw_bit_get_bits(&bs, 5);
                hdist = nw_bit_get_bits(&bs, 5);
                hclen = nw_bit_get_bits(&bs, 4);
                if (hlit < 0 || hdist < 0 || hclen < 0) return -1;

                hlit += 257;
                hdist += 1;
                hclen += 4;

                if (hlit > 286 || hdist > 30) return -1;

                memset(clengths, 0, sizeof(clengths));
                for (int i = 0; i < hclen; i++)
                {
                    int v = nw_bit_get_bits(&bs, 3);
                    if (v < 0) return -1;
                    clengths[order[i]] = (unsigned char)v;
                }

                if (nw_huffman_build(&code_tree, clengths, 19) != 0) return -1;

                total = hlit + hdist;
                memset(lengths, 0, sizeof(lengths));

                for (int i = 0; i < total;)
                {
                    int sym = nw_huffman_decode(&bs, &code_tree);
                    if (sym < 0) return -1;

                    if (sym <= 15)
                    {
                        lengths[i++] = (unsigned char)sym;
                    }
                    else if (sym == 16)
                    {
                        int prev, repeat;
                        if (i == 0) return -1;
                        repeat = nw_bit_get_bits(&bs, 2);
                        if (repeat < 0) return -1;
                        repeat += 3;
                        prev = lengths[i - 1];
                        while (repeat-- > 0 && i < total) lengths[i++] = (unsigned char)prev;
                    }
                    else if (sym == 17)
                    {
                        int repeat = nw_bit_get_bits(&bs, 3);
                        if (repeat < 0) return -1;
                        repeat += 3;
                        while (repeat-- > 0 && i < total) lengths[i++] = 0;
                    }
                    else if (sym == 18)
                    {
                        int repeat = nw_bit_get_bits(&bs, 7);
                        if (repeat < 0) return -1;
                        repeat += 11;
                        while (repeat-- > 0 && i < total) lengths[i++] = 0;
                    }
                    else
                    {
                        return -1;
                    }
                }

                if (nw_huffman_build(&lit, lengths, hlit) != 0) return -1;
                if (nw_huffman_build(&dist, lengths + hlit, hdist) != 0) return -1;
            }

            for (;;)
            {
                int sym = nw_huffman_decode(&bs, &lit);
                if (sym < 0) return -1;

                if (sym < 256)
                {
                    if (out >= dst_cap) return -1;
                    dst[out++] = (unsigned char)sym;
                }
                else if (sym == 256)
                {
                    break;
                }
                else
                {
                    int li = sym - 257;
                    int di;
                    int length, distance;

                    if (li < 0 || li >= 29) return -1;
                    length = nw_len_base[li] + nw_bit_get_bits(&bs, nw_len_extra[li]);
                    di = nw_huffman_decode(&bs, &dist);
                    if (di < 0 || di >= 30) return -1;
                    distance = nw_dist_base[di] + nw_bit_get_bits(&bs, nw_dist_extra[di]);
                    if (length < 0 || distance <= 0 ||
                        (unsigned int)distance > out ||
                        (unsigned int)length > dst_cap - out)
                        return -1;

                    for (int i = 0; i < length; i++)
                        dst[out] = dst[out - (unsigned int)distance], out++;
                }
            }
        }
        else
        {
            return -1;
        }
    }

    *dst_size = out;
    return 0;
}

/* ------------------------------------------------------------------ */
/* PNG                                                                 */
/* ------------------------------------------------------------------ */

static unsigned int nw_be32(const unsigned char* p)
{
    return ((unsigned int)p[0] << 24) |
           ((unsigned int)p[1] << 16) |
           ((unsigned int)p[2] << 8) |
           (unsigned int)p[3];
}

static int nw_paeth(int a, int b, int c)
{
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;

    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static int nw_decode_png(const unsigned char* src, unsigned int size,
                         uint16_t* out, unsigned int out_capacity,
                         unsigned int* width, unsigned int* height)
{
    static const unsigned char signature[8] = {
        137, 80, 78, 71, 13, 10, 26, 10
    };
    unsigned int w = 0, h = 0;
    int depth = 0, ctype = 0, interlace = 0;
    unsigned char palette[256 * 3];
    unsigned char trans[256];
    int palette_n = 0;
    unsigned int comp_size = 0;
    unsigned int pos = 8;

    memset(palette, 0, sizeof(palette));
    memset(trans, 255, sizeof(trans));

    if (size < 33) return -1;
    for (int i = 0; i < 8; i++)
        if (src[i] != signature[i]) return -1;

    while (pos + 12 <= size)
    {
        unsigned int length = nw_be32(src + pos);
        const unsigned char* data = src + pos + 8;
        const char* kind = (const char*)(src + pos + 4);

        if (length > size - pos - 12) return -1;

        if (kind[0] == 'I' && kind[1] == 'H' && kind[2] == 'D' && kind[3] == 'R')
        {
            w = nw_be32(data);
            h = nw_be32(data + 4);
            depth = data[8];
            ctype = data[9];
            interlace = data[12];
        }
        else if (kind[0] == 'P' && kind[1] == 'L' && kind[2] == 'T' && kind[3] == 'E')
        {
            if (length > sizeof(palette)) return -1;
            memcpy(palette, data, length);
            palette_n = (int)(length / 3);
        }
        else if (kind[0] == 't' && kind[1] == 'R' && kind[2] == 'N' && kind[3] == 'S')
        {
            if (ctype == 3)
            {
                if (length > 256) return -1;
                for (unsigned int i = 0; i < length; i++) trans[i] = data[i];
            }
        }
        else if (kind[0] == 'I' && kind[1] == 'D' && kind[2] == 'A' && kind[3] == 'T')
        {
            if (comp_size + length > NW_COMP_SIZE) return -1;
            memcpy(s_comp + comp_size, data, length);
            comp_size += length;
        }
        else if (kind[0] == 'I' && kind[1] == 'E' && kind[2] == 'N' && kind[3] == 'D')
        {
            break;
        }

        pos += 12 + length;
    }

    if (w == 0 || h == 0 || depth != 8 || interlace != 0) return -1;
    if (w > NW_INPUT_MAX || h > NW_INPUT_MAX) return -1;
    if (w * h > out_capacity) return -1;

    int channels;
    if (ctype == 0) channels = 1;
    else if (ctype == 2) channels = 3;
    else if (ctype == 3) channels = 1;
    else if (ctype == 4) channels = 2;
    else if (ctype == 6) channels = 4;
    else return -1;

    if (ctype == 3 && palette_n == 0) return -1;

    unsigned int stride = w * (unsigned int)channels;
    unsigned int raw_size = (stride + 1) * h;

    if (raw_size > NW_WORK_SIZE) return -1;
    /* PNG IDAT holds a zlib stream: 2 byte header + deflate + Adler-32. */
    if (comp_size < 6) return -1;
    if (nw_inflate(s_comp + 2, comp_size - 6, s_work, NW_WORK_SIZE, &raw_size) != 0) return -1;
    if (raw_size < (stride + 1) * h) return -1;

    for (unsigned int y = 0; y < h; y++)
    {
        unsigned char* row = s_work + y * (stride + 1);
        int filter = row[0];
        unsigned char* cur = row + 1;
        const unsigned char* prev = y > 0 ? s_work + (y - 1) * (stride + 1) + 1 : 0;

        if (filter > 4) return -1;

        for (unsigned int x = 0; x < stride; x++)
        {
            int a = x >= (unsigned int)channels ? cur[x - channels] : 0;
            int b = prev ? prev[x] : 0;
            int c = (prev && x >= (unsigned int)channels) ? prev[x - channels] : 0;
            int v = cur[x];

            if (filter == 1) v += a;
            else if (filter == 2) v += b;
            else if (filter == 3) v += (a + b) / 2;
            else if (filter == 4) v += nw_paeth(a, b, c);

            cur[x] = (unsigned char)v;
        }
    }

    for (unsigned int y = 0; y < h; y++)
    {
        const unsigned char* row = s_work + y * (stride + 1) + 1;

        for (unsigned int x = 0; x < w; x++)
        {
            const unsigned char* px = row + x * (unsigned int)channels;
            int r = 0, g = 0, b = 0;
            int alpha = 255;

            if (ctype == 0)
            {
                r = g = b = px[0];
            }
            else if (ctype == 2)
            {
                r = px[0]; g = px[1]; b = px[2];
            }
            else if (ctype == 3)
            {
                int index = px[0];
                if (index >= palette_n) return -1;
                r = palette[index * 3];
                g = palette[index * 3 + 1];
                b = palette[index * 3 + 2];
                alpha = trans[index];
            }
            else if (ctype == 4)
            {
                r = g = b = px[0];
                alpha = px[1];
            }
            else
            {
                r = px[0]; g = px[1]; b = px[2];
                alpha = px[3];
            }

            out[y * w + x] = alpha < 128
                ? (uint16_t)NW_IMAGE_TRANSPARENT
                : nw_rgb565(r, g, b);
        }
    }

    *width = w;
    *height = h;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Baseline JPEG                                                       */
/* ------------------------------------------------------------------ */

/* The JPEG entropy reader uses the same bit-buffer layout as DEFLATE. */
typedef bitstream_t jp_bits_t;

static int nw_jp_bit_get(jp_bits_t* bs)
{
    if (bs->count == 0)
    {
        unsigned char value;

        if (bs->pos >= bs->size) return -1;
        value = bs->data[bs->pos++];

        if (value == 0xFF)
        {
            while (bs->pos < bs->size && bs->data[bs->pos] == 0xFF) bs->pos++;
            if (bs->pos >= bs->size) return -1;
            if (bs->data[bs->pos] != 0x00) return -1;
            bs->pos++;
        }

        bs->bits = value;
        bs->count = 8;
    }

    {
        /* JPEG entropy bits are packed MSB-first. */
        int value = (int)((bs->bits >> 7) & 1u);
        bs->bits = (unsigned char)(bs->bits << 1);
        bs->count--;
        return value;
    }
}

static int nw_jp_bits_get(jp_bits_t* bs, int n)
{
    int value = 0;

    for (int i = 0; i < n; i++)
    {
        int bit = nw_jp_bit_get(bs);
        if (bit < 0) return -1;
        value |= bit << i;
    }
    return value;
}

/* JPEG's additional bits are written most-significant bit first. */
static int nw_jp_bits_get_msb(jp_bits_t* bs, int n)
{
    int value = 0;

    for (int i = 0; i < n; i++)
    {
        int bit = nw_jp_bit_get(bs);
        if (bit < 0) return -1;
        value = (value << 1) | bit;
    }
    return value;
}

static int nw_jp_extend(jp_bits_t* bs, int n)
{
    int value;

    if (n == 0) return 0;
    value = nw_jp_bits_get_msb(bs, n);
    if (value < 0) return 0;
    if (value < (1 << (n - 1))) value -= (1 << n) - 1;
    return value;
}

/* JPEG uses MSB-first Huffman codes (DEFLATE uses LSB-first). */
static int nw_jp_huffman_decode(jp_bits_t* bs, const huffman_t* h)
{
    int code = 0;

    for (int len = 1; len <= 16; len++)
    {
        int bit = nw_jp_bit_get(bs);
        int index;

        if (bit < 0) return -1;
        code = (code << 1) | bit;
        index = code - h->first[len];

        if (index >= 0 && index < h->count[len])
            return h->symbols[h->offset[len] + index];
    }
    return -1;
}

/* Consume a restart marker before an MCU if one is pending. */
static void nw_jp_restart(jp_bits_t* bs)
{
    bs->count = 0;
    bs->bits = 0;

    if (bs->pos + 1 < bs->size &&
        bs->data[bs->pos] == 0xFF &&
        bs->data[bs->pos + 1] >= 0xD0 &&
        bs->data[bs->pos + 1] <= 0xD7)
    {
        bs->pos += 2;
    }
}

static const unsigned char nw_jp_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

static const int nw_jp_idct[8][8] = {
    { 181, 181, 181, 181, 181, 181, 181, 181 },
    { 251, 213, 142,  50, -50, -142, -213, -251 },
    { 237,  98, -98, -237, -237, -98, 98, 237 },
    { 213, -50, -251, -142, 142, 251, 50, -213 },
    { 181, -181, -181, 181, 181, -181, -181, 181 },
    { 142, -251,  50, 213, -213, -50, 251, -142 },
    {  98, -237, 237, -98, -98, 237, -237, 98 },
    {  50, -142, 213, -251, 251, -213, 142, -50 }
};

typedef struct {
    int id;
    int h, v;
    int quant;
    int dc_table;
    int ac_table;
    int predictor;
    unsigned char* plane;
} jp_component_t;

static void nw_jp_idct_block(const int* coeff, unsigned char* block)
{
    int tmp[8][8];

    for (int v = 0; v < 8; v++)
    {
        for (int x = 0; x < 8; x++)
        {
            int sum = 0;
            for (int u = 0; u < 8; u++)
                sum += nw_jp_idct[u][x] * coeff[v * 8 + u];
            tmp[x][v] = sum;
        }
    }

    for (int y = 0; y < 8; y++)
    {
        for (int x = 0; x < 8; x++)
        {
            int sum = 0;
            int value;

            for (int v = 0; v < 8; v++)
                sum += nw_jp_idct[v][y] * tmp[x][v];

            /* IDCT is centered on zero; JPEG samples are shifted by 128. */
            value = ((sum + 131072) >> 18) + 128;
            if (value < 0) value = 0;
            if (value > 255) value = 255;
            block[y * 8 + x] = (unsigned char)value;
        }
    }
}

static int nw_decode_jpeg(const unsigned char* src, unsigned int size,
                          uint16_t* out, unsigned int out_capacity,
                          unsigned int* width, unsigned int* height)
{
    static unsigned char s_quant[4][64];
    huffman_t dc_tables[4], ac_tables[4];
    jp_component_t comps[3];
    int ncomp = 0;
    int hmax = 1, vmax = 1;
    unsigned int w = 0, h = 0;
    unsigned int restart_interval = 0;
    unsigned int pos = 2;
    int have_dc[4] = {0}, have_ac[4] = {0};
    int sos_seen = 0;
    jp_bits_t bs;

    if (size < 4 || src[0] != 0xFF || src[1] != 0xD8) return -1;

    memset(s_quant, 0, sizeof(s_quant));
    memset(s_planes, 0, 3u * NW_PLANE_SIZE);
    memset(comps, 0, sizeof(comps));
    memset(&bs, 0, sizeof(bs));

    while (pos + 1 < size)
    {
        unsigned char marker;
        unsigned int length;
        const unsigned char* seg;

        while (pos < size && src[pos] != 0xFF) pos++;
        while (pos < size && src[pos] == 0xFF) pos++;
        if (pos >= size) break;
        marker = src[pos++];

        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7))
            continue;
        if (marker == 0xD9) break;
        if (pos + 2 > size) return -1;

        length = ((unsigned int)src[pos] << 8) | src[pos + 1];
        if (length < 2 || pos + length > size) return -1;
        seg = src + pos + 2;

        if (marker == 0xDB)
        {
            unsigned int p = 0;
            while (p + 1 < length - 2)
            {
                int pq = seg[p] >> 4;
                int tq = seg[p] & 0x0F;
                p++;
                if (tq >= 4) return -1;

                if (pq == 0)
                {
                    if (p + 64 > length - 2) return -1;
                    memcpy(s_quant[tq], seg + p, 64);
                    p += 64;
                }
                else
                {
                    if (p + 128 > length - 2) return -1;
                    for (int i = 0; i < 64; i++)
                        s_quant[tq][i] = (unsigned char)((seg[p + i * 2] << 8) | seg[p + i * 2 + 1]);
                    p += 128;
                }
            }
        }
        else if (marker == 0xC0)
        {
            int precision;
            unsigned int p = 0;

            if (length < 8) return -1;
            precision = seg[p++];
            h = ((unsigned int)seg[p] << 8) | seg[p + 1]; p += 2;
            w = ((unsigned int)seg[p] << 8) | seg[p + 1]; p += 2;
            ncomp = seg[p++];

            if (precision != 8 || ncomp < 1 || ncomp > 3) return -1;
            if (w == 0 || h == 0 || w > NW_INPUT_MAX || h > NW_INPUT_MAX) return -1;
            if (w * h > out_capacity) return -1;
            if (length - 2 < (unsigned int)(6 + ncomp * 3)) return -1;

            for (int i = 0; i < ncomp; i++)
            {
                comps[i].id = seg[p++];
                comps[i].h = seg[p] >> 4;
                comps[i].v = seg[p] & 0x0F;
                p++;
                comps[i].quant = seg[p++];
                comps[i].plane = s_planes + (unsigned)i * NW_PLANE_SIZE;

                if (comps[i].h < 1 || comps[i].h > 4 ||
                    comps[i].v < 1 || comps[i].v > 4 ||
                    comps[i].quant >= 4) return -1;

                if (comps[i].h > hmax) hmax = comps[i].h;
                if (comps[i].v > vmax) vmax = comps[i].v;
            }
        }
        else if (marker == 0xC4)
        {
            unsigned int p = 0;
            while (p + 1 < length - 2)
            {
                int tc = seg[p] >> 4;
                int th = seg[p] & 0x0F;
                unsigned int count = 0;
                unsigned char bits[16];
                unsigned char lengths[288];

                p++;
                if (th >= 4) return -1;
                if (p + 16 > length - 2) return -1;
                memcpy(bits, seg + p, 16);
                p += 16;

                for (int i = 0; i < 16; i++) count += bits[i];
                if (count == 0 || count > 288 || p + count > length - 2) return -1;

                {
                    unsigned int k = 0;
                    memset(lengths, 0, sizeof(lengths));
                    for (int len = 1; len <= 16; len++)
                    {
                        for (unsigned int j = 0; j < bits[len - 1]; j++)
                        {
                            unsigned int sym = seg[p + k++];
                            if (sym >= 288) return -1;
                            lengths[sym] = (unsigned char)len;
                        }
                    }
                }

                if (tc == 0)
                {
                    if (nw_huffman_build(&dc_tables[th], lengths, 288) != 0) return -1;
                    have_dc[th] = 1;
                }
                else
                {
                    if (nw_huffman_build(&ac_tables[th], lengths, 288) != 0) return -1;
                    have_ac[th] = 1;
                }
                p += count;
            }
        }
        else if (marker == 0xDD)
        {
            if (length < 4) return -1;
            restart_interval = ((unsigned int)seg[0] << 8) | seg[1];
        }
        else if (marker == 0xDA)
        {
            int ns;
            unsigned int p = 0;

            if (ncomp == 0 || length < 6) return -1;
            ns = seg[p++];
            if (ns != ncomp) return -1;

            for (int i = 0; i < ns; i++)
            {
                int id = seg[p++];
                int tables = seg[p++];
                int found = -1;

                for (int c = 0; c < ncomp; c++)
                    if (comps[c].id == id) found = c;

                if (found < 0) return -1;
                comps[found].dc_table = tables >> 4;
                comps[found].ac_table = tables & 0x0F;

                if (!have_dc[comps[found].dc_table] || !have_ac[comps[found].ac_table])
                    return -1;
            }
            p += 3; /* Ss, Se, Ah/Al: baseline only */

            bs.data = src + pos + length;
            bs.size = size - (pos + length);
            bs.pos = 0;
            bs.bits = 0;
            bs.count = 0;
            sos_seen = 1;
            break;
        }

        pos += length;
    }

    if (!sos_seen || w == 0 || h == 0) return -1;

    {
        unsigned int mcus_x = (w + (unsigned int)(8 * hmax) - 1) / (unsigned int)(8 * hmax);
        unsigned int mcus_y = (h + (unsigned int)(8 * vmax) - 1) / (unsigned int)(8 * vmax);
        unsigned int mcu = 0;

        for (unsigned int my = 0; my < mcus_y; my++)
        {
            for (unsigned int mx = 0; mx < mcus_x; mx++)
            {
                if (restart_interval != 0 && mcu != 0 &&
                    mcu % restart_interval == 0)
                {
                    nw_jp_restart(&bs);
                    for (int c = 0; c < ncomp; c++) comps[c].predictor = 0;
                }

                for (int c = 0; c < ncomp; c++)
                {
                    jp_component_t* comp = &comps[c];
                    int sx_scale = hmax / comp->h;
                    int sy_scale = vmax / comp->v;
                    const unsigned char* quant = s_quant[comp->quant];
                    huffman_t* dc = &dc_tables[comp->dc_table];
                    huffman_t* ac = &ac_tables[comp->ac_table];

                    for (int by = 0; by < comp->v; by++)
                    {
                        for (int bx = 0; bx < comp->h; bx++)
                        {
                            int coeff[64];
                            unsigned char block[64];
                            int k;

                            memset(coeff, 0, sizeof(coeff));

                            {
                                int sym = nw_jp_huffman_decode(&bs, dc);
                                int diff;
                                if (sym < 0 || sym > 15) return -1;
                                diff = nw_jp_extend(&bs, sym);
                                comp->predictor += diff;
                                coeff[0] = comp->predictor * (int)quant[0];
                            }

                            k = 1;
                            while (k < 64)
                            {
                                int rs = nw_jp_huffman_decode(&bs, ac);
                                int run, size;

                                if (rs < 0) return -1;
                                if (rs == 0) break;

                                run = rs >> 4;
                                size = rs & 0x0F;

                                if (size == 0)
                                {
                                    if (run == 15) k += 16;
                                    else break;
                                    continue;
                                }

                                k += run;
                                if (k >= 64) break;

                                {
                                    int index = nw_jp_zigzag[k];
                                    coeff[index] = nw_jp_extend(&bs, size) * (int)quant[index];
                                }
                                k++;
                            }

                            nw_jp_idct_block(coeff, block);

                            {
                                int x0 = (int)((mx * (unsigned int)hmax + (unsigned int)(bx * sx_scale)) * 8u);
                                int y0 = (int)((my * (unsigned int)vmax + (unsigned int)(by * sy_scale)) * 8u);

                                for (int sy = 0; sy < 8; sy++)
                                {
                                    for (int sx = 0; sx < 8; sx++)
                                    {
                                        int px = x0 + sx * sx_scale;
                                        int py = y0 + sy * sy_scale;
                                        int value = block[sy * 8 + sx];

                                        for (int dy = 0; dy < sy_scale; dy++)
                                        {
                                            int yy = py + dy;
                                            if (yy < 0 || (unsigned int)yy >= h) continue;
                                            for (int dx = 0; dx < sx_scale; dx++)
                                            {
                                                int xx = px + dx;
                                                if (xx < 0 || (unsigned int)xx >= w) continue;
                                                comp->plane[(unsigned int)yy * w + (unsigned int)xx] =
                                                    (unsigned char)value;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                mcu++;
            }
        }
    }

    for (unsigned int y = 0; y < h; y++)
    {
        for (unsigned int x = 0; x < w; x++)
        {
            unsigned int index = y * w + x;
            int r, g, b;

            if (ncomp == 1)
            {
                r = g = b = comps[0].plane[index];
            }
            else
            {
                int yy = comps[0].plane[index];
                int cb = comps[1].plane[index] - 128;
                int cr = comps[2].plane[index] - 128;

                r = yy + ((356 * cr + 128) >> 8);
                g = yy - ((88 * cb + 178 * cr + 128) >> 8);
                b = yy + ((454 * cb + 128) >> 8);
            }

            out[index] = nw_rgb565(r, g, b);
        }
    }

    *width = w;
    *height = h;
    return 0;
}

int nw_image_decode(const unsigned char* src, unsigned int size,
                    uint16_t* out, unsigned int out_capacity,
                    unsigned int* width, unsigned int* height)
{
    unsigned int fw = 0, fh = 0;
    int result;

    if (src == 0 || out == 0 || width == 0 || height == 0) return -1;
    if (size < 4 || out_capacity == 0) return -1;

    int png = src[0] == 137 && src[1] == 'P' && src[2] == 'N' && src[3] == 'G';
    if (!png && !(src[0] == 0xFF && src[1] == 0xD8)) return -1;

    const unsigned int bytes[4] = { NW_WORK_SIZE, NW_COMP_SIZE,
                                    NW_INPUT_PIXELS * 2u, 3u * NW_PLANE_SIZE };
    uintptr_t block[4] = { 0, 0, 0, 0 };
    int ready = 1;
    for (int i = 0; i < 4; i++)
    {
        block[i] = pmm_alloc_contiguous_pages((bytes[i] + 4095u) / 4096u, 1, 0);
        if (!block[i]) ready = 0;
    }
    result = -1;
    if (ready)
    {
        s_work = (unsigned char*)block[0];
        s_comp = (unsigned char*)block[1];
        s_full = (uint16_t*)block[2];
        s_planes = (unsigned char*)block[3];
        result = png
            ? nw_decode_png(src, size, s_full, NW_INPUT_PIXELS, &fw, &fh)
            : nw_decode_jpeg(src, size, s_full, NW_INPUT_PIXELS, &fw, &fh);
        if (result == 0 && fw && fh)
            nw_image_scale_out(s_full, fw, fh, out, out_capacity, width, height);
        else
            result = -1;
    }
    for (int i = 0; i < 4; i++)
        if (block[i]) pmm_free_pages(block[i], (bytes[i] + 4095u) / 4096u);
    return result;
}
