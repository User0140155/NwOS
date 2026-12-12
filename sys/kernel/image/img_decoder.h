#ifndef NWOS_IMAGE_DECODER_H
#define NWOS_IMAGE_DECODER_H

#include <stdint.h>

/* RGB565 value reserved for fully transparent pixels. */
#define NW_IMAGE_TRANSPARENT 0x0001u

/* Input pictures up to 640x480 are accepted (PNG and baseline JPEG). */
#define NW_IMAGE_MAX_WIDTH  640u
#define NW_IMAGE_MAX_HEIGHT 480u
#define NW_IMAGE_MAX_PIXELS (NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT)

/*
 * Decode a PNG or baseline JPEG file into a caller supplied RGB565 buffer.
 * src/size point at the raw file bytes; out must hold at least
 * out_capacity uint16_t values. If the picture has more pixels than fit in
 * out_capacity it is scaled down with its aspect ratio preserved. Transparent
 * pixels are written as NW_IMAGE_TRANSPARENT.
 *
 * Returns 0 on success, -1 on unsupported/corrupt input.
 */
int nw_image_decode(const unsigned char* src, unsigned int size,
                    uint16_t* out, unsigned int out_capacity,
                    unsigned int* width, unsigned int* height);

#endif
