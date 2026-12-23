#include "img_encoder.h"

/* Self-contained PNG and baseline JPEG encoders for the NwOS framebuffer.
 * No libc/libm: everything uses fixed-point integer arithmetic. */

#define NW_MAX_ENCODE_W 640u
#define NW_MAX_ENCODE_H 480u

/* ------------------------------------------------------------------ */
/* Shared byte sink                                                    */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t* buf;
    unsigned int cap;
    unsigned int pos;
    int overflow;
} nw_writer_t;

static void wr_byte(nw_writer_t* w, unsigned int b)
{
    if (w->pos >= w->cap)
    {
        w->overflow = 1;
        return;
    }
    w->buf[w->pos++] = (uint8_t)b;
}

static void wr_bytes(nw_writer_t* w, const uint8_t* src, unsigned int n)
{
    for (unsigned int i = 0; i < n; ++i)
        wr_byte(w, src[i]);
}

static void wr_u16_be(nw_writer_t* w, unsigned int v)
{
    wr_byte(w, (v >> 8) & 0xFFu);
    wr_byte(w, v & 0xFFu);
}

static void wr_u32_be(nw_writer_t* w, unsigned int v)
{
    wr_byte(w, (v >> 24) & 0xFFu);
    wr_byte(w, (v >> 16) & 0xFFu);
    wr_byte(w, (v >> 8) & 0xFFu);
    wr_byte(w, v & 0xFFu);
}

static void wr_u16_le(nw_writer_t* w, unsigned int v)
{
    wr_byte(w, v & 0xFFu);
    wr_byte(w, (v >> 8) & 0xFFu);
}

static void wr_u32_le(nw_writer_t* w, unsigned int v)
{
    wr_byte(w, v & 0xFFu);
    wr_byte(w, (v >> 8) & 0xFFu);
    wr_byte(w, (v >> 16) & 0xFFu);
    wr_byte(w, (v >> 24) & 0xFFu);
}

/* ------------------------------------------------------------------ */
/* PNG: 8-bit palette, filter 0 per row, stored DEFLATE blocks         */
/* ------------------------------------------------------------------ */

static uint32_t nw_crc32_update(uint32_t crc, const uint8_t* data,
                                unsigned int len)
{
    for (unsigned int i = 0; i < len; ++i)
    {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return crc;
}

static void png_chunk(nw_writer_t* w, const char type[4],
                      const uint8_t* payload, unsigned int len)
{
    uint32_t crc = 0xFFFFFFFFu;

    wr_u32_be(w, len);
    wr_bytes(w, (const uint8_t*)type, 4);
    wr_bytes(w, payload, len);

    crc = nw_crc32_update(crc, (const uint8_t*)type, 4);
    crc = nw_crc32_update(crc, payload, len);
    wr_u32_be(w, crc ^ 0xFFFFFFFFu);
}

static uint8_t s_png_indices[NW_MAX_ENCODE_W * NW_MAX_ENCODE_H];

static int png_quantize(const uint8_t* rgb, unsigned int n,
                        uint8_t palette[256 * 3], unsigned int* palette_size)
{
    uint32_t colors[256];
    unsigned int count = 0;

    for (unsigned int i = 0; i < n; ++i)
    {
        uint32_t c = ((uint32_t)rgb[i * 3] << 16) |
                     ((uint32_t)rgb[i * 3 + 1] << 8) |
                     (uint32_t)rgb[i * 3 + 2];
        unsigned int j;
        for (j = 0; j < count; ++j)
            if (colors[j] == c) break;
        if (j == count)
        {
            if (count == 256u)
                break;
            colors[count++] = c;
        }
    }

    if (count <= 256u)
    {
        for (unsigned int i = 0; i < count; ++i)
        {
            palette[i * 3]     = (uint8_t)(colors[i] >> 16);
            palette[i * 3 + 1] = (uint8_t)(colors[i] >> 8);
            palette[i * 3 + 2] = (uint8_t)colors[i];
        }
        for (unsigned int i = 0; i < n; ++i)
        {
            uint32_t c = ((uint32_t)rgb[i * 3] << 16) |
                         ((uint32_t)rgb[i * 3 + 1] << 8) |
                         (uint32_t)rgb[i * 3 + 2];
            unsigned int j = 0;
            while (j < count && colors[j] != c) ++j;
            s_png_indices[i] = (uint8_t)j;
        }
        *palette_size = count;
        return 1;
    }

    /* More than 256 distinct colours: fixed 3-3-2 RGB palette. */
    for (unsigned int r = 0; r < 8u; ++r)
        for (unsigned int g = 0; g < 8u; ++g)
            for (unsigned int b = 0; b < 4u; ++b)
            {
                unsigned int idx = (r << 5) | (g << 2) | b;
                palette[idx * 3]     = (uint8_t)(r * 36 + 18);
                palette[idx * 3 + 1] = (uint8_t)(g * 36 + 18);
                palette[idx * 3 + 2] = (uint8_t)(b * 72 + 36);
            }
    for (unsigned int i = 0; i < n; ++i)
    {
        unsigned int idx = ((unsigned int)(rgb[i * 3] >> 5) << 5) |
                           ((unsigned int)(rgb[i * 3 + 1] >> 5) << 2) |
                           (unsigned int)(rgb[i * 3 + 2] >> 6);
        s_png_indices[i] = (uint8_t)idx;
    }
    *palette_size = 256u;
    return 1;
}

int nw_png_encode_rgb(const uint8_t* rgb, unsigned int width,
                      unsigned int height, uint8_t* out,
                      unsigned int out_capacity, unsigned int* out_size)
{
    nw_writer_t w;
    uint8_t palette[256 * 3];
    unsigned int palette_size = 0;
    unsigned int raw_size;
    unsigned int idat_len_pos, idat_start;
    unsigned int raw_pos = 0;
    uint32_t a = 1u, b = 0u;

    if (!rgb || !out || !out_size || width == 0 || height == 0 ||
        width > NW_MAX_ENCODE_W || height > NW_MAX_ENCODE_H)
        return 0;

    w.buf = out;
    w.cap = out_capacity;
    w.pos = 0;
    w.overflow = 0;

    static const uint8_t sig[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    wr_bytes(&w, sig, sizeof(sig));

    {
        uint8_t ihdr[13];
        ihdr[0] = (uint8_t)(width >> 24);
        ihdr[1] = (uint8_t)(width >> 16);
        ihdr[2] = (uint8_t)(width >> 8);
        ihdr[3] = (uint8_t)width;
        ihdr[4] = (uint8_t)(height >> 24);
        ihdr[5] = (uint8_t)(height >> 16);
        ihdr[6] = (uint8_t)(height >> 8);
        ihdr[7] = (uint8_t)height;
        ihdr[8] = 8;  /* bit depth */
        ihdr[9] = 3;  /* indexed colour */
        ihdr[10] = 0; /* deflate */
        ihdr[11] = 0; /* adaptive filtering */
        ihdr[12] = 0; /* no interlace */
        png_chunk(&w, "IHDR", ihdr, sizeof(ihdr));
    }

    png_quantize(rgb, width * height, palette, &palette_size);
    png_chunk(&w, "PLTE", palette, palette_size * 3);

    raw_size = height * (1u + width);
    wr_u32_be(&w, raw_size);
    wr_bytes(&w, (const uint8_t*)"IDAT", 4);
    idat_len_pos = w.pos - 8;
    idat_start = w.pos;

    /* zlib header: 32K window, no compression, check bits valid */
    wr_byte(&w, 0x78);
    wr_byte(&w, 0x01);

    /* Stored DEFLATE blocks, each <= 65535 raw bytes. */
    while (raw_pos < raw_size)
    {
        unsigned int chunk = raw_size - raw_pos;
        if (chunk > 65535u) chunk = 65535u;

        wr_byte(&w, raw_pos + chunk == raw_size ? 0x01 : 0x00);
        wr_u16_le(&w, chunk);
        wr_u16_le(&w, ~chunk & 0xFFFFu);

        for (unsigned int i = 0; i < chunk; ++i)
        {
            unsigned int pos = raw_pos + i;
            uint8_t v = (pos % (1u + width) == 0u)
                            ? 0u /* PNG filter type None */
                            : s_png_indices[pos - pos / (1u + width)];
            wr_byte(&w, v);
            a = (a + v) % 65521u;
            b = (b + a) % 65521u;
        }
        raw_pos += chunk;
    }

    wr_u32_be(&w, (b << 16) | a);

    if (w.overflow) return 0;
    out[idat_len_pos]     = (uint8_t)((w.pos - idat_start) >> 24);
    out[idat_len_pos + 1] = (uint8_t)((w.pos - idat_start) >> 16);
    out[idat_len_pos + 2] = (uint8_t)((w.pos - idat_start) >> 8);
    out[idat_len_pos + 3] = (uint8_t)(w.pos - idat_start);

    {
        uint32_t crc = 0xFFFFFFFFu;
        crc = nw_crc32_update(crc, (const uint8_t*)"IDAT", 4);
        crc = nw_crc32_update(crc, out + idat_start, w.pos - idat_start);
        wr_u32_be(&w, crc ^ 0xFFFFFFFFu);
    }

    png_chunk(&w, "IEND", (const uint8_t*)"", 0);
    if (w.overflow) return 0;

    *out_size = w.pos;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Baseline JPEG (4:4:4, quality 80, Annex K Huffman tables)           */
/* ------------------------------------------------------------------ */

static const uint8_t jpeg_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

static const uint8_t jpeg_q_lum[64] = {
    16, 11, 10, 16, 24, 40, 51, 61,
    12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56,
    14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77,
    24, 35, 55, 64, 81, 104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101,
    72, 92, 95, 98, 112, 100, 103, 99
};

static const uint8_t jpeg_q_chr[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99
};

static const uint8_t jpeg_dc_lum_bits[16] = {
    0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0
};
static const uint8_t jpeg_dc_lum_vals[12] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};
static const uint8_t jpeg_dc_chr_bits[16] = {
    0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
};
static const uint8_t jpeg_dc_chr_vals[12] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};

static const uint8_t jpeg_ac_lum_bits[16] = {
    0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d
};
static const uint8_t jpeg_ac_lum_vals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,
    0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,
    0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,
    0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,
    0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,
    0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,
    0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,
    0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,
    0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,
    0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,
    0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

static const uint8_t jpeg_ac_chr_bits[16] = {
    0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77
};
static const uint8_t jpeg_ac_chr_vals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,
    0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,
    0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,
    0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,
    0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,
    0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,
    0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,
    0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,
    0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,
    0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,
    0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

/* alpha(u) * cos((2x+1)*u*pi/16) * 256 */
static const int16_t jpeg_dct[8][8] = {
    { 181, 181, 181, 181, 181, 181, 181, 181 },
    { 251, 213, 142,  50, -50,-142,-213,-251 },
    { 237,  98, -98,-237,-237, -98,  98, 237 },
    { 213, -50,-251,-142, 142, 251,  50,-213 },
    { 181,-181,-181, 181, 181,-181,-181, 181 },
    { 142,-251,  50, 213,-213, -50, 251,-142 },
    {  98,-237, 237, -98, -98, 237,-237,  98 },
    {  50,-142, 213,-251, 251,-213, 142, -50 }
};

typedef struct {
    uint32_t bitbuf;
    int bitcnt;
    uint8_t* out;
    unsigned int cap;
    unsigned int pos;
    int overflow;
} jp_bits_t;

static void jp_put_byte(jp_bits_t* bs, uint8_t b)
{
    if (bs->pos >= bs->cap)
    {
        bs->overflow = 1;
        return;
    }
    bs->out[bs->pos++] = b;
}

static void jp_put_bits(jp_bits_t* bs, unsigned int value, int nbits)
{
    if (nbits <= 0) return;
    bs->bitbuf = (bs->bitbuf << nbits) | (value & ((1u << nbits) - 1u));
    bs->bitcnt += nbits;
    while (bs->bitcnt >= 8)
    {
        bs->bitcnt -= 8;
        uint8_t b = (uint8_t)((bs->bitbuf >> bs->bitcnt) & 0xFFu);
        jp_put_byte(bs, b);
        if (b == 0xFFu) jp_put_byte(bs, 0x00u);
    }
    bs->bitbuf &= (1u << bs->bitcnt) - 1u;
}

static void jp_flush(jp_bits_t* bs)
{
    if (bs->bitcnt > 0)
    {
        jp_put_bits(bs, (1u << (8 - bs->bitcnt)) - 1u, 8 - bs->bitcnt);
    }
    bs->bitcnt = 0;
}

typedef struct {
    uint16_t code[256];
    uint8_t length[256];
} jp_huff_t;

static void jp_huff_build(jp_huff_t* h, const uint8_t bits[16],
                          const uint8_t* vals, int nvals)
{
    int code = 0, k = 0;
    for (int len = 1; len <= 16; ++len)
    {
        for (int i = 0; i < bits[len - 1]; ++i)
        {
            if (k < nvals)
            {
                h->code[vals[k]] = (uint16_t)code;
                h->length[vals[k]] = (uint8_t)len;
            }
            ++k;
            ++code;
        }
        code <<= 1;
    }
}

static int jp_category(int v)
{
    int a = v < 0 ? -v : v;
    int n = 0;
    while (a != 0) { ++n; a >>= 1; }
    return n;
}

static void jp_encode_dc(jp_bits_t* bs, const jp_huff_t* h, int diff)
{
    int cat = jp_category(diff);
    jp_put_bits(bs, h->code[cat], h->length[cat]);
    if (cat > 0)
    {
        unsigned int bits = (diff > 0) ? (unsigned int)diff
                                       : (unsigned int)(diff + (1 << cat) - 1);
        jp_put_bits(bs, bits, cat);
    }
}

static void jp_encode_block(jp_bits_t* bs, const int16_t coeff[64],
                            const jp_huff_t* dc_huff, const jp_huff_t* ac_huff,
                            int* prev_dc)
{
    int dc = coeff[0] - *prev_dc;
    *prev_dc = coeff[0];
    jp_encode_dc(bs, dc_huff, dc);

    int zero_run = 0;
    int last_nonzero = 0;
    for (int z = 1; z < 64; ++z)
    {
        int v = coeff[jpeg_zigzag[z]];
        if (v == 0)
        {
            ++zero_run;
            continue;
        }
        while (zero_run >= 16)
        {
            jp_put_bits(bs, ac_huff->code[0xF0], ac_huff->length[0xF0]);
            zero_run -= 16;
        }
        int cat = jp_category(v);
        int sym = (zero_run << 4) | cat;
        jp_put_bits(bs, ac_huff->code[sym], ac_huff->length[sym]);
        unsigned int bits = (v > 0) ? (unsigned int)v
                                    : (unsigned int)(v + (1 << cat) - 1);
        jp_put_bits(bs, bits, cat);
        zero_run = 0;
        last_nonzero = z;
    }
    if (zero_run > 0 || last_nonzero < 63)
        jp_put_bits(bs, ac_huff->code[0x00], ac_huff->length[0x00]);
}

static void jp_dct8x8(const uint8_t* pix, int stride,
                      const uint8_t q[64], int16_t out[64])
{
    int tmp[64];

    for (int u = 0; u < 8; ++u)
        for (int y = 0; y < 8; ++y)
        {
            int sum = 0;
            for (int x = 0; x < 8; ++x)
                sum += ((int)pix[y * stride + x] - 128) * jpeg_dct[u][x];
            tmp[u * 8 + y] = sum;
        }

    for (int u = 0; u < 8; ++u)
        for (int v = 0; v < 8; ++v)
        {
            int sum = 0;
            for (int y = 0; y < 8; ++y)
                sum += tmp[u * 8 + y] * jpeg_dct[v][y];
            int value = (sum + 131072) >> 18; /* divide by 4*256*256 */
            int n = q[v * 8 + u];
            int qv = (value >= 0) ? ((value + n / 2) / n)
                                  : -(((-value) + n / 2) / n);
            out[v * 8 + u] = (int16_t)qv;
        }
}

static void jp_rgb_to_ycbcr(uint8_t r, uint8_t g, uint8_t b,
                            uint8_t* y, uint8_t* cb, uint8_t* cr)
{
    int ri = (int)r, gi = (int)g, bi = (int)b;
    *y  = (uint8_t)(( 77 * ri + 150 * gi +  29 * bi + 128) >> 8);
    *cb = (uint8_t)(((-43 * ri -  85 * gi + 128 * bi + 32768) >> 8));
    *cr = (uint8_t)(((128 * ri - 107 * gi -  21 * bi + 32768) >> 8));
}

int nw_jpeg_encode_rgb(const uint8_t* rgb, unsigned int width,
                       unsigned int height, uint8_t* out,
                       unsigned int out_capacity, unsigned int* out_size)
{
    nw_writer_t w;
    uint8_t q_lum[64], q_chr[64];
    uint8_t comp_y[64], comp_cb[64], comp_cr[64];
    jp_huff_t dc_lum, dc_chr, ac_lum, ac_chr;
    jp_bits_t bs;
    int prev_dc[3] = { 0, 0, 0 };

    if (!rgb || !out || !out_size || width == 0 || height == 0 ||
        width > NW_MAX_ENCODE_W || height > NW_MAX_ENCODE_H)
        return 0;

    w.buf = out;
    w.cap = out_capacity;
    w.pos = 0;
    w.overflow = 0;

    /* Quality 80: scale = 200 - 2*80 = 40 */
    for (int i = 0; i < 64; ++i)
    {
        int z = jpeg_zigzag[i];
        int a = (jpeg_q_lum[z] * 40 + 50) / 100;
        int b = (jpeg_q_chr[z] * 40 + 50) / 100;
        q_lum[i] = (uint8_t)(a < 1 ? 1 : (a > 255 ? 255 : a));
        q_chr[i] = (uint8_t)(b < 1 ? 1 : (b > 255 ? 255 : b));
    }

    jp_huff_build(&dc_lum, jpeg_dc_lum_bits, jpeg_dc_lum_vals, 12);
    jp_huff_build(&dc_chr, jpeg_dc_chr_bits, jpeg_dc_chr_vals, 12);
    jp_huff_build(&ac_lum, jpeg_ac_lum_bits, jpeg_ac_lum_vals, 162);
    jp_huff_build(&ac_chr, jpeg_ac_chr_bits, jpeg_ac_chr_vals, 162);

    wr_u16_be(&w, 0xFFD8u); /* SOI */

    /* APP0 / JFIF */
    wr_u16_be(&w, 0xFFE0u);
    wr_u16_be(&w, 16u);
    wr_bytes(&w, (const uint8_t*)"JFIF\0", 5);
    wr_byte(&w, 1); wr_byte(&w, 1);
    wr_byte(&w, 0);
    wr_u16_be(&w, 1); wr_u16_be(&w, 1);
    wr_byte(&w, 0); wr_byte(&w, 0);

    /* DQT: two quantisation tables in zigzag order */
    wr_u16_be(&w, 0xFFDBu);
    wr_u16_be(&w, 2u + 2u * 65u);
    wr_byte(&w, 0x00);
    wr_bytes(&w, q_lum, 64);
    wr_byte(&w, 0x01);
    wr_bytes(&w, q_chr, 64);

    /* SOF0 */
    wr_u16_be(&w, 0xFFC0u);
    wr_u16_be(&w, 17u);
    wr_byte(&w, 8);
    wr_u16_be(&w, height);
    wr_u16_be(&w, width);
    wr_byte(&w, 3);
    wr_byte(&w, 1); wr_byte(&w, 0x11); wr_byte(&w, 0);
    wr_byte(&w, 2); wr_byte(&w, 0x11); wr_byte(&w, 1);
    wr_byte(&w, 3); wr_byte(&w, 0x11); wr_byte(&w, 1);

    /* DHT */
    wr_u16_be(&w, 0xFFC4u);
    wr_u16_be(&w, 2u + (1u + 16u + 12u) * 2u + (1u + 16u + 162u) * 2u);
    wr_byte(&w, 0x00); wr_bytes(&w, jpeg_dc_lum_bits, 16);
    wr_bytes(&w, jpeg_dc_lum_vals, 12);
    wr_byte(&w, 0x10); wr_bytes(&w, jpeg_ac_lum_bits, 16);
    wr_bytes(&w, jpeg_ac_lum_vals, 162);
    wr_byte(&w, 0x01); wr_bytes(&w, jpeg_dc_chr_bits, 16);
    wr_bytes(&w, jpeg_dc_chr_vals, 12);
    wr_byte(&w, 0x11); wr_bytes(&w, jpeg_ac_chr_bits, 16);
    wr_bytes(&w, jpeg_ac_chr_vals, 162);

    /* SOS */
    wr_u16_be(&w, 0xFFDAu);
    wr_u16_be(&w, 12u);
    wr_byte(&w, 3);
    wr_byte(&w, 1); wr_byte(&w, 0x00);
    wr_byte(&w, 2); wr_byte(&w, 0x11);
    wr_byte(&w, 3); wr_byte(&w, 0x11);
    wr_byte(&w, 0); wr_byte(&w, 63); wr_byte(&w, 0);

    bs.out = out;
    bs.cap = out_capacity;
    bs.pos = w.pos;
    bs.bitbuf = 0;
    bs.bitcnt = 0;
    bs.overflow = 0;

    for (unsigned int by = 0; by < height; by += 8)
    {
        for (unsigned int bx = 0; bx < width; bx += 8)
        {
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                {
                    unsigned int px = bx + (unsigned int)x;
                    unsigned int py = by + (unsigned int)y;
                    const uint8_t* p = rgb + (py * width + px) * 3u;
                    uint8_t yy, cb, cr;
                    jp_rgb_to_ycbcr(p[0], p[1], p[2], &yy, &cb, &cr);
                    comp_y[y * 8 + x]  = yy;
                    comp_cb[y * 8 + x] = cb;
                    comp_cr[y * 8 + x] = cr;
                }

            int16_t coeff[64];
            jp_dct8x8(comp_y, 8, q_lum, coeff);
            jp_encode_block(&bs, coeff, &dc_lum, &ac_lum, &prev_dc[0]);
            jp_dct8x8(comp_cb, 8, q_chr, coeff);
            jp_encode_block(&bs, coeff, &dc_chr, &ac_chr, &prev_dc[1]);
            jp_dct8x8(comp_cr, 8, q_chr, coeff);
            jp_encode_block(&bs, coeff, &dc_chr, &ac_chr, &prev_dc[2]);
        }
    }

    jp_flush(&bs);
    if (bs.overflow) return 0;

    w.pos = bs.pos;
    wr_u16_be(&w, 0xFFD9u); /* EOI */
    if (w.overflow) return 0;

    *out_size = w.pos;
    return 1;
}
