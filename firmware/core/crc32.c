#include "crc32.h"

uint32_t crc32(uint32_t crc, const void *data, unsigned n)
{
    const uint8_t *d = data;
    uint32_t c = ~crc;

    while (n--) {
        c ^= *d++;
        for (unsigned k = 0; k < 8; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
