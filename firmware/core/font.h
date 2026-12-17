/* The display's fonts and symbols, made by tools/font.py. A glyph's bitmap: its rows
 * from the top, each (w + 7) / 8 bytes, the leftmost dot in the highest bit; 1 is ink.
 * The signs in strings: \x7f the degree; \x80 plus-minus and \x81 ohm, text only. */
#ifndef FONT_H
#define FONT_H

#include <stdint.h>

typedef struct {
    uint8_t w;
    uint16_t at;
} glyph_t;

typedef struct {
    uint8_t height, baseline;  /* the baseline from the top */
    const char *chars;
    const glyph_t *glyphs;
    const uint8_t *bits;
} font_t;

extern const font_t font_room, font_room2, font_time, font_change, font_row, font_text;

enum symbol {
    SYM_SUN, SYM_MOON, SYM_SNOW, SYM_FLAME, SYM_WINDOW, SYM_LOCK, SYM_ZIGBEE, SYM_BLUETOOTH,
    SYM_CELL, SYM_CELL_HALF, SYM_CELL_EMPTY, SYM_CELL_CROSSED, SYM_CELL_BAD, SYM_CLOCK, SYM_ALARM,
    SYM_HOLIDAY, SYM_COUNT
};
#define SYMBOL_SIZE 28
extern const uint8_t symbols[SYM_COUNT][SYMBOL_SIZE * 4];

#endif
