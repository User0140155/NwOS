#include "nwlz.h"

#define HASH_BITS 13
#define MIN_MATCH 4u
#define MAX_MATCH (MIN_MATCH + 127u)
#define MAX_LITERALS 128u

static unsigned int hash4(const unsigned char* p)
{
    unsigned int v = (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
                     ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
    return (v * 2654435761u) >> (32 - HASH_BITS);
}

static int put_literals(const unsigned char* src, unsigned int from,
                        unsigned int to, unsigned char* dst,
                        unsigned int* out, unsigned int cap)
{
    while (from < to)
    {
        unsigned int n = to - from;

        if (n > MAX_LITERALS)
            n = MAX_LITERALS;
        if (*out + n + 1u > cap)
            return 0;

        dst[(*out)++] = (unsigned char)(n - 1u);
        for (unsigned int i = 0; i < n; i++)
            dst[(*out)++] = src[from++];
    }

    return 1;
}

unsigned int nwlz_compress(const unsigned char* src, unsigned int len,
                           unsigned char* dst, unsigned int cap)
{
    static unsigned int table[1u << HASH_BITS];
    unsigned int pos = 0;
    unsigned int literal_start = 0;
    unsigned int out = 0;

    for (unsigned int i = 0; i < (1u << HASH_BITS); i++)
        table[i] = 0;

    while (pos + MIN_MATCH <= len)
    {
        unsigned int h = hash4(src + pos);
        unsigned int cand = table[h];
        unsigned int match = 0;

        table[h] = pos + 1u;

        if (cand != 0 && pos - (cand - 1u) <= 0xFFFFu)
        {
            const unsigned char* a = src + cand - 1u;
            unsigned int max = len - pos;

            if (max > MAX_MATCH)
                max = MAX_MATCH;
            while (match < max && a[match] == src[pos + match])
                match++;
        }

        if (match < MIN_MATCH)
        {
            pos++;
            continue;
        }

        unsigned int distance = pos - (cand - 1u);

        if (!put_literals(src, literal_start, pos, dst, &out, cap) ||
            out + 3u > cap)
            return 0;

        dst[out++] = (unsigned char)(0x80u | (match - MIN_MATCH));
        dst[out++] = (unsigned char)(distance & 0xFFu);
        dst[out++] = (unsigned char)(distance >> 8);

        pos += match;
        literal_start = pos;
    }

    if (!put_literals(src, literal_start, len, dst, &out, cap))
        return 0;

    return out;
}

int nwlz_decompress(const unsigned char* src, unsigned int len,
                    unsigned char* dst, unsigned int out_len)
{
    unsigned int in = 0;
    unsigned int out = 0;

    while (in < len)
    {
        unsigned int t = src[in++];

        if (t < 0x80u)
        {
            unsigned int n = t + 1u;

            if (n > len - in || n > out_len - out)
                return 0;
            while (n--)
                dst[out++] = src[in++];
        }
        else
        {
            unsigned int n = (t & 0x7Fu) + MIN_MATCH;
            unsigned int distance;

            if (len - in < 2u)
                return 0;
            distance = (unsigned int)src[in] | ((unsigned int)src[in + 1u] << 8);
            in += 2u;

            if (distance == 0 || distance > out || n > out_len - out)
                return 0;
            while (n--)
            {
                dst[out] = dst[out - distance];
                out++;
            }
        }
    }

    return out == out_len;
}
