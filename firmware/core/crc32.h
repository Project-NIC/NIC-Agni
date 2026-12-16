/* CRC-32, IEEE's, as zlib's crc32: start at 0, and chain by passing the last value back. */
#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

uint32_t crc32(uint32_t crc, const void *data, unsigned n);

#endif
