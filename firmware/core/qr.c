/* A QR code of version 2-M in the alphanumeric mode (qr.h; ISO/IEC 18004:2015): the data and their
 * Reed-Solomon code words in one block, the function patterns, the data placed in the standard's
 * zigzag, the eight masks scored and the lowest kept, the format information in its two copies. */
#include "qr.h"

#include <stdlib.h>
#include <string.h>

#define DATA 28u  /* version 2-M: 44 code words, 28 of data and 16 of correction, one block */
#define ECC 16u
#define LIMIT 38u /* characters in the alphanumeric mode */

typedef uint8_t grid_t[QR_SIZE][QR_ROW];

static const char alnum[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

static bool get(const grid_t g, int x, int y) { return g[y][x / 8] >> (x % 8) & 1u; }

static void put(grid_t g, int x, int y, bool dark)
{
    if (dark)
        g[y][x / 8] |= (uint8_t)(1u << x % 8);
    else
        g[y][x / 8] &= (uint8_t)~(1u << x % 8);
}

/* --- the data -------------------------------------------------------------------------------- */

static void bits(uint8_t *buf, unsigned *at, uint32_t v, unsigned n)
{
    while (n--) {
        if (v >> n & 1u)
            buf[*at / 8] |= (uint8_t)(0x80u >> *at % 8);
        (*at)++;
    }
}

static int code(char c)
{
    const char *p = c ? strchr(alnum, c) : NULL;
    return p ? (int)(p - alnum) : -1;
}

/* The mode 0010, the count in 9 bits, pairs in 11 bits and a last one in 6; the terminator of up
 * to four zeros, the byte filled, then the pad bytes 0xEC and 0x11 in turn (7.4.4, 7.4.10). */
static bool encode(const char *text, uint8_t data[DATA])
{
    const size_t n = strlen(text);
    unsigned at = 0;

    if (n > LIMIT)
        return false;
    memset(data, 0, DATA);
    bits(data, &at, 2u, 4);
    bits(data, &at, (uint32_t)n, 9);
    for (size_t i = 0; i < n; i += 2) {
        const int a = code(text[i]), b = i + 1 < n ? code(text[i + 1]) : 0;
        if (a < 0 || b < 0)
            return false;
        if (i + 1 < n)
            bits(data, &at, (uint32_t)(a * 45 + b), 11);
        else
            bits(data, &at, (uint32_t)a, 6);
    }
    const unsigned room = DATA * 8u - at;
    at += room < 4u ? room : 4u;
    at = (at + 7u) & ~7u;
    for (unsigned k = 0; at < DATA * 8u; k++)
        bits(data, &at, k % 2u ? 0x11u : 0xECu, 8);
    return true;
}

/* GF(256) by the polynomial x^8 + x^4 + x^3 + x^2 + 1 (7.5.2). */
static uint8_t mul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) {
        if (b & 1u)
            r ^= a;
        a = (uint8_t)(a << 1 ^ (a & 0x80u ? 0x1Du : 0u));
        b >>= 1;
    }
    return r;
}

/* The 16 correction code words: the data divided by the generator with the roots 2^0 to 2^15. */
static void correction(const uint8_t data[DATA], uint8_t out[ECC])
{
    uint8_t gen[ECC] = {0};
    uint8_t root = 1;

    gen[ECC - 1] = 1;
    for (unsigned i = 0; i < ECC; i++) {
        for (unsigned j = 0; j < ECC; j++) {
            gen[j] = mul(gen[j], root);
            if (j + 1 < ECC)
                gen[j] ^= gen[j + 1];
        }
        root = mul(root, 2);
    }
    memset(out, 0, ECC);
    for (unsigned i = 0; i < DATA; i++) {
        const uint8_t f = data[i] ^ out[0];
        memmove(out, out + 1, ECC - 1);
        out[ECC - 1] = 0;
        for (unsigned j = 0; j < ECC; j++)
            out[j] ^= mul(gen[j], f);
    }
}

/* --- the symbol ------------------------------------------------------------------------------ */

static void fixed(grid_t g, grid_t f, int x, int y, bool dark)
{
    put(g, x, y, dark);
    put(f, x, y, true);
}

static int distance(int dx, int dy)
{
    dx = abs(dx);
    dy = abs(dy);
    return dx > dy ? dx : dy;
}

/* The timing patterns, the three finders with their separators, the one alignment pattern at
 * 18, 18 (annex E) and the format's places (7.3). */
static void patterns(grid_t g, grid_t f)
{
    static const int finders[3][2] = {{3, 3}, {QR_SIZE - 4, 3}, {3, QR_SIZE - 4}};

    for (int i = 0; i < QR_SIZE; i++) {
        fixed(g, f, 6, i, i % 2 == 0);
        fixed(g, f, i, 6, i % 2 == 0);
    }
    for (int k = 0; k < 3; k++)
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -4; dx <= 4; dx++) {
                const int x = finders[k][0] + dx, y = finders[k][1] + dy;
                if (x >= 0 && y >= 0 && x < QR_SIZE && y < QR_SIZE)
                    fixed(g, f, x, y, distance(dx, dy) != 2 && distance(dx, dy) != 4);
            }
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            fixed(g, f, 18 + dx, 18 + dy, distance(dx, dy) != 1);
}

/* The format information: the level M (00) and the mask, BCH(15, 5) by 0x537 and XORed by
 * 0x5412, in its two copies, and the dark module beside the lower one (7.9). */
static void format(grid_t g, grid_t f, unsigned mask)
{
    unsigned rem = mask;
    for (int i = 0; i < 10; i++)
        rem = rem << 1 ^ (rem >> 9) * 0x537u;
    const unsigned v = (mask << 10 | rem) ^ 0x5412u;
#define BIT(i) ((v >> (i) & 1u) != 0)
    for (int i = 0; i <= 5; i++)
        fixed(g, f, 8, i, BIT(i));
    fixed(g, f, 8, 7, BIT(6));
    fixed(g, f, 8, 8, BIT(7));
    fixed(g, f, 7, 8, BIT(8));
    for (int i = 9; i < 15; i++)
        fixed(g, f, 14 - i, 8, BIT(i));
    for (int i = 0; i < 8; i++)
        fixed(g, f, QR_SIZE - 1 - i, 8, BIT(i));
    for (int i = 8; i < 15; i++)
        fixed(g, f, 8, QR_SIZE - 15 + i, BIT(i));
    fixed(g, f, 8, QR_SIZE - 8, true);
#undef BIT
}

/* The code words in two-module columns from the right, up and down in turn, the timing column
 * skipped; the remainder bits stay light (7.7.3). */
static void place(grid_t g, const grid_t f, const uint8_t *words, unsigned n)
{
    unsigned i = 0;
    for (int right = QR_SIZE - 1; right >= 1; right -= 2) {
        if (right == 6)
            right = 5;
        for (int v = 0; v < QR_SIZE; v++)
            for (int j = 0; j < 2; j++) {
                const int x = right - j;
                const int y = (right + 1) & 2 ? v : QR_SIZE - 1 - v;
                if (!get(f, x, y) && i < n * 8u) {
                    put(g, x, y, words[i / 8] >> (7 - i % 8) & 1u);
                    i++;
                }
            }
    }
}

static bool masked(unsigned mask, int x, int y)
{
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

static void apply(grid_t g, const grid_t f, unsigned mask)
{
    for (int y = 0; y < QR_SIZE; y++)
        for (int x = 0; x < QR_SIZE; x++)
            if (!get(f, x, y) && masked(mask, x, y))
                put(g, x, y, !get(g, x, y));
}

/* --- the penalty (7.8.3) --------------------------------------------------------------------- */

/* A module of a row (across) or a column, light outside the symbol. */
static bool at(const grid_t g, bool across, int line, int k)
{
    if (k < 0 || k >= QR_SIZE)
        return false;
    return across ? get(g, k, line) : get(g, line, k);
}

static bool light_run(const grid_t g, bool across, int line, int from)
{
    for (int k = from; k < from + 4; k++)
        if (at(g, across, line, k))
            return false;
    return true;
}

static unsigned penalty(const grid_t g)
{
    static const bool finder[7] = {1, 0, 1, 1, 1, 0, 1};
    unsigned p = 0, dark = 0;

    for (int t = 0; t < 2; t++)
        for (int line = 0; line < QR_SIZE; line++) {
            int run = 1;
            for (int k = 1; k <= QR_SIZE; k++) {  /* N1: five or more alike, 3 and 1 more each */
                if (k < QR_SIZE && at(g, t, line, k) == at(g, t, line, k - 1))
                    run++;
                else {
                    if (run >= 5)
                        p += 3u + (unsigned)(run - 5);
                    run = 1;
                }
            }
            for (int k = 0; k + 7 <= QR_SIZE; k++) {  /* N3: 1:1:3:1:1 beside four light, 40 */
                bool is = !at(g, t, line, k - 1) || !at(g, t, line, k + 7);
                for (int j = 0; j < 7 && is; j++)
                    is = at(g, t, line, k + j) == finder[j];
                if (!is)
                    continue;  /* the pattern bounded by light, four wide on one side at least */
                p += 40u * ((light_run(g, t, line, k - 4) && !at(g, t, line, k + 7))
                            + (light_run(g, t, line, k + 7) && !at(g, t, line, k - 1)));
            }
        }
    for (int y = 0; y < QR_SIZE; y++)
        for (int x = 0; x < QR_SIZE; x++) {
            const bool c = get(g, x, y);
            dark += c;
            if (x + 1 < QR_SIZE && y + 1 < QR_SIZE && get(g, x + 1, y) == c
                && get(g, x, y + 1) == c && get(g, x + 1, y + 1) == c)
                p += 3u;  /* N2: a block of 2 by 2 alike */
        }
    const unsigned total = QR_SIZE * QR_SIZE;  /* N4: 10 for each 5 % off half dark */
    const unsigned off = (unsigned)abs((int)(dark * 20u) - (int)(total * 10u));
    return p + ((off + total - 1u) / total - 1u) * 10u;
}

/* --- the whole ------------------------------------------------------------------------------- */

bool qr_make(const char *text, uint8_t out[QR_SIZE][QR_ROW])
{
    uint8_t words[DATA + ECC];
    grid_t base, f, g;
    unsigned best = 0, low = UINT32_MAX;

    if (!encode(text, words))
        return false;
    correction(words, words + DATA);
    memset(base, 0, sizeof base);
    memset(f, 0, sizeof f);
    patterns(base, f);
    format(base, f, 0);  /* its places kept from the data */
    place(base, f, words, DATA + ECC);
    for (unsigned m = 0; m < 8; m++) {
        memcpy(g, base, sizeof g);
        apply(g, f, m);
        format(g, f, m);
        const unsigned p = penalty(g);
        if (p < low) {
            low = p;
            best = m;
        }
    }
    memcpy(g, base, sizeof g);
    apply(g, f, best);
    format(g, f, best);
    memcpy(out, g, sizeof g);
    return true;
}
