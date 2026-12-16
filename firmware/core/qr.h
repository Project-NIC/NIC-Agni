/* A QR code for the setup code on the display (ISO/IEC 18004:2015): version 2, 25 by 25 modules,
 * error correction M, the alphanumeric mode, which holds 38 characters; Matter's onboarding
 * payload has 22. The mask is the one of the eight with the lowest penalty by the standard's four
 * rules. */
#ifndef QR_H
#define QR_H

#include <stdbool.h>
#include <stdint.h>

#define QR_SIZE 25
#define QR_ROW ((QR_SIZE + 7) / 8)

/* The modules, row by row, bit x % 8 of byte x / 8, set where dark; false where the text is longer
 * than 38 characters or has one outside the alphanumeric set: 0-9, A-Z, space and $%*+-./: */
bool qr_make(const char *text, uint8_t out[QR_SIZE][QR_ROW]);

#endif
