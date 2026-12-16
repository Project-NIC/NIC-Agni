/* The picture in RAM and its way to the memory LCD: only the lines that changed are written
 * (PRINCIPLE.md, The display). */
#ifndef DRAW_H
#define DRAW_H

#include <stdbool.h>

#include "font.h"

/* The panel's own lines: 240 gate lines of 300 dots each (TQ3C-8EAF0-E1YCA08-00, 7, 9-1), the
 * picture 300 across and 240 down. */
#define LCD_W 300
#define LCD_H 240
#define LCD_ROW ((LCD_W + 7) / 8)  /* the bytes of a line, the last 4 bits unused */

/* At a start the panel's memory holds black and white at random: the first flush is whole. */
void draw_start(void);
void draw_clear(void);
void draw_fill(int x, int y, int w, int h, bool ink);
void draw_invert(int x, int y, int w, int h);
/* A text; the characters 1 to SYM_COUNT draw the symbols, from SYM_SUN on, centred on the line. */
int draw_width(const font_t *f, const char *s);
int draw_text(const font_t *f, int x, int y, const char *s);  /* the x after the text */
void draw_symbol(int x, int y, enum symbol s);
/* The changed lines to the panel; inverted, the whole picture turned over, and back at the next
 * flush, two whole rewrites. */
void draw_flush(bool inverted);

#endif
