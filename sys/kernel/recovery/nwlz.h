#ifndef NWLZ_H
#define NWLZ_H

#define NWLZ_BLOCK 65536u

unsigned int nwlz_compress(const unsigned char* src, unsigned int len,
                           unsigned char* dst, unsigned int cap);

int nwlz_decompress(const unsigned char* src, unsigned int len,
                    unsigned char* dst, unsigned int out_len);

#endif
