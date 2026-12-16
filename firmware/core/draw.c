#include "draw.h"

#include <string.h>

#include "../port/port.h"

#define ROW LCD_ROW

static uint8_t pic[LCD_H][ROW];    /* what is drawn */
static uint8_t shown[LCD_H][ROW];  /* what the panel holds */
static bool was_inverted, whole;

void draw_start(void)
{
    was_inverted = false;
    whole = true;
}

void draw_clear(void) { memset(pic, 0, sizeof pic); }

static void dot(int x, int y, int how)  /* 0 white, 1 black, 2 turned over */
{
    if (x < 0 || y < 0 || x >= LCD_W || y >= LCD_H)
        return;
    uint8_t *b = &pic[y][x >> 3];
    const uint8_t m = (uint8_t)(0x80u >> (x & 7));
    *b = how == 2 ? *b ^ m : how ? *b | m : *b & (uint8_t)~m;
}

void draw_fill(int x, int y, int w, int h, bool ink)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            dot(i, j, ink);
}

void draw_invert(int x, int y, int w, int h)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            dot(i, j, 2);
}

static const glyph_t *glyph(const font_t *f, char c, const uint8_t **bits)
{
    const char *at = c ? strchr(f->chars, c) : NULL;
    if (!at)
        at = f->chars;  /* a character the font lacks shows as its first, a space */
    const glyph_t *g = &f->glyphs[at - f->chars];
    *bits = f->bits + g->at;
    return g;
}

static bool is_symbol(char c) { return (uint8_t)c >= 1 && (uint8_t)c <= SYM_COUNT; }

int draw_width(const font_t *f, const char *s)
{
    const uint8_t *bits;
    int w = 0;

    for (; *s; s++)
        w += is_symbol(*s) ? SYMBOL_SIZE + 2 : glyph(f, *s, &bits)->w;
    return w;
}

int draw_text(const font_t *f, int x, int y, const char *s)
{
    const uint8_t *bits;

    for (; *s; s++) {
        if (is_symbol(*s)) {
            draw_symbol(x + 1, y + (f->height - SYMBOL_SIZE) / 2, (enum symbol)(*s - 1));
            x += SYMBOL_SIZE + 2;
            continue;
        }
        const glyph_t *g = glyph(f, *s, &bits);
        const int bytes = (g->w + 7) / 8;
        for (int j = 0; j < f->height; j++)
            for (int i = 0; i < g->w; i++)
                if (bits[j * bytes + i / 8] & (0x80u >> (i & 7)))
                    dot(x + i, y + j, 1);
        x += g->w;
    }
    return x;
}

void draw_symbol(int x, int y, enum symbol s)
{
    for (int j = 0; j < SYMBOL_SIZE; j++)
        for (int i = 0; i < SYMBOL_SIZE; i++)
            if (symbols[s][j * 4 + i / 8] & (0x80u >> (i & 7)))
                dot(x + i, y + j, 1);
}

static void turn(void)
{
    for (unsigned j = 0; j < LCD_H; j++)
        for (unsigned i = 0; i < ROW; i++)
            pic[j][i] ^= 0xFFu;
}

void draw_flush(bool inverted)
{
    if (inverted != was_inverted)
        whole = true;
    if (inverted)
        turn();
    for (unsigned y = 0; y < LCD_H;) {
        if (!whole && !memcmp(pic[y], shown[y], ROW)) {
            y++;
            continue;
        }
        unsigned n = 1;
        while (y + n < LCD_H && (whole || memcmp(pic[y + n], shown[y + n], ROW)))
            n++;
        port_lcd((uint16_t)y, (uint16_t)n, pic[y]);
        memcpy(shown[y], pic[y], ROW * n);
        y += n;
    }
    if (inverted)
        turn();
    was_inverted = inverted;
    whole = false;
}
