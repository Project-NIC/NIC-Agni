/* SHA-256 (FIPS 180-4) and HMAC-SHA-256 (RFC 2104), for the signature of the phone's writes. */
#ifndef SHA256_H
#define SHA256_H

#include <stdint.h>

typedef struct {
    uint32_t h[8];
    uint64_t length;
    uint8_t block[64];
    unsigned used;
} sha256_t;

void sha256_start(sha256_t *s);
void sha256_add(sha256_t *s, const void *data, unsigned n);
void sha256_end(sha256_t *s, uint8_t out[32]);

typedef struct {
    sha256_t inner;
    uint8_t outer_pad[64];
} hmac_t;

/* A key of at most 64 B, as the unit's 32 B. */
void hmac_start(hmac_t *m, const uint8_t *key, unsigned key_n);
void hmac_add(hmac_t *m, const void *data, unsigned n);
void hmac_end(hmac_t *m, uint8_t out[32]);

#endif
