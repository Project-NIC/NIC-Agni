"""The display's fonts and symbols, made into core/font.c and core/font.h.

The glyphs are rasterized from DejaVu Sans (Bitstream Vera's licence, DejaVu's changes in the
public domain), whose notice goes into font.c; the symbols are drawn here. Run on a computer that
has the DejaVu fonts (Debian's fonts-dejavu-core): python3 tools/font.py
"""
import os
import re
from PIL import Image, ImageDraw, ImageFont

DEJAVU = "/usr/share/fonts/truetype/dejavu/"
NOTICE = "/usr/share/doc/fonts-dejavu-core/copyright"
HERE = os.path.dirname(os.path.abspath(__file__))
DEG = "\x7f"  # the places in the firmware's strings of the degree sign, plus-minus and ohm
PM = "\x80"
OHM = "\x81"
SIGNS = {DEG: "°", PM: "±", OHM: "Ω"}

FONTS = [  # name, file, size, characters
    ("room", "DejaVuSans-Bold.ttf", 86, " -.%0123456789EFO" + DEG),   # the room's temperature
    ("room2", "DejaVuSans-Bold.ttf", 68, " -.%0123456789EFO" + DEG),  # the humidity; a wider room
    ("time", "DejaVuSans-Bold.ttf", 24, " -:0123456789"),            # the time, by the date
    ("change", "DejaVuSans-Bold.ttf", 36, " -:0123456789P"),          # a program's change
    ("row", "DejaVuSans-Bold.ttf", 26, "".join(chr(c) for c in range(32, 127)) + DEG),
    ("text", "DejaVuSans.ttf", 24, "".join(chr(c) for c in range(32, 127)) + DEG + PM + OHM),
]
SYMBOL = 28


def glyphs(file, size, chars):
    font = ImageFont.truetype(DEJAVU + file, size)
    ascent, descent = font.getmetrics()
    top = font.getbbox("0")[1] if "0" in chars else 0
    height = ascent + (descent if "g" in chars else 0) - top
    baseline = ascent - top
    out = []
    for ch in chars:
        c = SIGNS.get(ch, ch)
        w = max(1, round(font.getlength(c)))
        img = Image.new("1", (w, height), 0)
        ImageDraw.Draw(img).text((0, -top), c, font=font, fill=1)
        out.append((ch, w, img))
    return height, baseline, out


def rows(img):
    w, h = img.size
    px = img.load()
    data = []
    for y in range(h):
        for x0 in range(0, w, 8):
            b = 0
            for k in range(8):
                if x0 + k < w and px[x0 + k, y]:
                    b |= 0x80 >> k
            data.append(b)
    return data


def symbols():
    s = SYMBOL
    c = s / 2
    pics = {}

    def new():
        img = Image.new("1", (s, s), 0)
        return img, ImageDraw.Draw(img)

    img, d = new()  # the sun
    d.ellipse((c - 7, c - 7, c + 7, c + 7), fill=1)
    for k in range(8):
        import math
        a = k * math.pi / 4
        d.line((c + 10 * math.cos(a), c + 10 * math.sin(a), c + 13 * math.cos(a),
                c + 13 * math.sin(a)), fill=1, width=3)
    pics["SUN"] = img
    img, d = new()  # the moon
    d.ellipse((3, 3, s - 4, s - 4), fill=1)
    d.ellipse((10, 0, s + 3, s - 8), fill=0)
    pics["MOON"] = img
    img, d = new()  # the snowflake
    import math
    for k in range(3):
        a = k * math.pi / 3 + math.pi / 2
        dx, dy = 12 * math.cos(a), 12 * math.sin(a)
        d.line((c - dx, c - dy, c + dx, c + dy), fill=1, width=3)
    pics["SNOW"] = img
    img, d = new()  # the flame
    d.polygon([(c, 1), (c + 9, 13), (c + 9, 20), (c + 4, 26), (c - 4, 26), (c - 9, 20),
               (c - 9, 13), (c - 3, 7), (c - 2, 14)], fill=1)
    d.ellipse((c - 4, 16, c + 4, 25), fill=0)
    pics["FLAME"] = img
    img, d = new()  # the window
    d.rectangle((3, 2, s - 4, s - 3), outline=1, width=3)
    d.line((c, 2, c, s - 3), fill=1, width=2)
    d.line((3, c, s - 4, c), fill=1, width=2)
    pics["WINDOW"] = img
    img, d = new()  # the lock
    d.arc((7, 1, s - 8, 19), 180, 360, fill=1, width=3)
    d.line((7, 10, 7, 13), fill=1, width=3)
    d.line((s - 9, 10, s - 9, 13), fill=1, width=3)
    d.rectangle((4, 13, s - 5, s - 2), fill=1)
    pics["LOCK"] = img
    img, d = new()  # Zigbee: a Z in a ring
    d.ellipse((1, 1, s - 2, s - 2), outline=1, width=2)
    d.line([(8, 8), (s - 9, 8), (8, s - 9), (s - 9, s - 9)], fill=1, width=3)
    pics["ZIGBEE"] = img
    img, d = new()  # Bluetooth's rune
    d.line([(8, 8), (19, 19), (c, 25), (c, 2), (19, 8), (8, 19)], fill=1, width=2)
    pics["BLUETOOTH"] = img
    for name, level in (("CELL", 1.0), ("CELL_HALF", 0.5), ("CELL_EMPTY", 0.0)):
        img, d = new()  # a cell lying, its plus on the right
        d.rectangle((1, 7, s - 5, s - 8), outline=1, width=2)
        d.rectangle((s - 4, 11, s - 2, s - 12), fill=1)
        if level:
            d.rectangle((4, 10, 4 + round((s - 12) * level), s - 11), fill=1)
        pics[name] = img
    img, d = new()
    d.rectangle((1, 7, s - 5, s - 8), outline=1, width=2)
    d.rectangle((s - 4, 11, s - 2, s - 12), fill=1)
    d.line((5, 3, s - 9, s - 4), fill=1, width=3)
    d.line((5, s - 4, s - 9, 3), fill=1, width=3)
    pics["CELL_CROSSED"] = img
    img, d = new()
    d.rectangle((1, 7, s - 5, s - 8), outline=1, width=2)
    d.rectangle((s - 4, 11, s - 2, s - 12), fill=1)
    d.rectangle((c - 3, 9, c, 15), fill=1)
    d.rectangle((c - 3, 17, c, 19), fill=1)
    pics["CELL_BAD"] = img
    img, d = new()  # the clock
    d.ellipse((1, 1, s - 2, s - 2), outline=1, width=3)
    d.line((c, c, c, 6), fill=1, width=3)
    d.line((c, c, c + 7, c), fill=1, width=3)
    pics["CLOCK"] = img
    img, d = new()  # the alarm clock: a ring on two legs, its two bells
    d.ellipse((4, 5, s - 5, s - 4), outline=1, width=3)
    d.chord((0, 0, 11, 11), 135, 315, fill=1)
    d.chord((s - 12, 0, s - 1, 11), 225, 45, fill=1)
    d.line((8, s - 6, 4, s - 1), fill=1, width=3)
    d.line((s - 9, s - 6, s - 5, s - 1), fill=1, width=3)
    d.line((c, c + 1, c, 10), fill=1, width=2)
    d.line((c, c + 1, c + 5, c + 1), fill=1, width=2)
    pics["ALARM"] = img
    img, d = new()  # the holiday: a suitcase
    d.rectangle((2, 9, s - 3, s - 4), outline=1, width=3)
    d.rectangle((9, 3, s - 10, 10), outline=1, width=2)
    d.line((2, 17, s - 3, 17), fill=1, width=2)
    pics["HOLIDAY"] = img
    return pics


def c_array(name, data):
    lines = []
    for i in range(0, len(data), 16):
        lines.append("    " + ", ".join("0x%02x" % b for b in data[i:i + 16]) + ",")
    return "static const uint8_t %s[%d] = {\n%s\n};\n" % (name, len(data), "\n".join(lines))


def main():
    notice = open(NOTICE).read()
    lic = notice[notice.index("Copyright: Copyright (c) 2003"):]
    lic = lic[:lic.index("\nFiles:", 1) if "\nFiles:" in lic[1:] else len(lic)]
    lic = re.sub(r"\n \.\n", "\n\n", lic).replace("\n ", "\n")
    c = ["/* Made by tools/font.py; not edited by hand. The glyphs are rasterized from DejaVu",
         " * Sans, whose notice follows.", " *"]
    c += [(" * " + l).rstrip() for l in lic.strip().splitlines()]
    c += [" */", '#include "font.h"', ""]
    h = ["/* The display's fonts and symbols, made by tools/font.py. A glyph's bitmap: its rows",
         " * from the top, each (w + 7) / 8 bytes, the leftmost dot in the highest bit; 1 is ink.",
         " * The signs in strings: \\x7f the degree; \\x80 plus-minus and \\x81 ohm, text only. */",
         "#ifndef FONT_H", "#define FONT_H", "", "#include <stdint.h>", "",
         "typedef struct {", "    uint8_t w;", "    uint16_t at;", "} glyph_t;", "",
         "typedef struct {", "    uint8_t height, baseline;  /* the baseline from the top */",
         "    const char *chars;",
         "    const glyph_t *glyphs;", "    const uint8_t *bits;", "} font_t;", "",
         "extern const font_t " + ", ".join("font_" + f[0] for f in FONTS) + ";", ""]
    for name, file, size, chars in FONTS:
        height, baseline, gl = glyphs(file, size, chars)
        bits, table = [], []
        for ch, w, img in gl:
            table.append((w, len(bits)))
            bits += rows(img)
        c.append(c_array(name + "_bits", bits))
        c.append("static const glyph_t %s_glyphs[%d] = {" % (name, len(table)))
        c += ["    {%d, %d}," % t for t in table]
        c.append("};")
        c.append("static const char %s_chars[] =" % name)
        plain = [ch for ch in chars if ch not in SIGNS]
        for i in range(0, len(plain), 60):
            text = "".join("\\" + ch if ch in "\"\\" else ch for ch in plain[i:i + 60])
            c.append('    "%s"' % text)
        c += ['    "\\x%02x"' % ord(ch) for ch in chars if ch in SIGNS]
        c[-1] += ";"
        c.append('const font_t font_%s = {%d, %d, %s_chars, %s_glyphs, %s_bits};\n'
                 % (name, height, baseline, name, name, name))
        wid = {ch: w for ch, w, _ in gl}
        print(name, "height", height, "widths", {k: wid[k] for k in list(wid)[:6]},
              "bytes", len(bits))
    pics = symbols()
    h.append("enum symbol {")
    syms = ["SYM_" + n for n in pics] + ["SYM_COUNT"]
    line = "   "
    for k, n in enumerate(syms):
        part = " " + n + ("," if k + 1 < len(syms) else "")
        if len(line) + len(part) > 99:
            h.append(line)
            line = "   "
        line += part
    h.append(line)
    h.append("};")
    h.append("#define SYMBOL_SIZE %d" % SYMBOL)
    h.append("extern const uint8_t symbols[SYM_COUNT][SYMBOL_SIZE * 4];")
    h += ["", "#endif"]
    c.append("const uint8_t symbols[SYM_COUNT][SYMBOL_SIZE * 4] = {")
    for n, img in pics.items():
        data = rows(img)
        c.append("    {  /* %s */" % n)
        for i in range(0, len(data), 14):
            c.append("        " + ", ".join("0x%02x" % b for b in data[i:i + 14]) + ",")
        c.append("    },")
    c.append("};")
    open(os.path.join(HERE, "../core/font.c"), "w").write("\n".join(c) + "\n")
    open(os.path.join(HERE, "../core/font.h"), "w").write("\n".join(h) + "\n")


main()
