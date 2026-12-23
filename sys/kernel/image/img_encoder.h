#ifndef NWOS_IMAGE_ENCODER_H
#define NWOS_IMAGE_ENCODER_H

#include <stdint.h>

/*
 * Encode a tightly packed top-down RGB888 image (3 bytes per pixel) into a
 * PNG (8-bit indexed colour, stored DEFLATE) or a baseline JPEG (4:4:4,
 * standard Huffman tables, quality 80).
 *
 * Returns 1 on success, 0 on invalid arguments or if the encoded image does
 * not fit into out_capacity.
 */
int nw_png_encode_rgb(const uint8_t* rgb, unsigned int width,
                      unsigned int height, uint8_t* out,
                      unsigned int out_capacity, unsigned int* out_size);

int nw_jpeg_encode_rgb(const uint8_t* rgb, unsigned int width,
                       unsigned int height, uint8_t* out,
                       unsigned int out_capacity, unsigned int* out_size);

#endif
