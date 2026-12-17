#!/usr/bin/env python3
"""The page's icon, the unit's flame as tools/font.py draws it on the display: icon-192.png and
icon-512.png, made here and kept in the repository.
    python3 page/icon.py"""
import os
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))


def icon(size):
    k = size / 32  # the flame's own grid is 28 dots, here with 2 around
    img = Image.new("RGB", (size, size), "#20262e")
    d = ImageDraw.Draw(img)
    c = 14

    def at(x, y):
        return ((x + 2) * k, (y + 2) * k)

    d.polygon([at(*p) for p in ((c, 1), (c + 9, 13), (c + 9, 20), (c + 4, 26), (c - 4, 26),
                                (c - 9, 20), (c - 9, 13), (c - 3, 7), (c - 2, 14))],
              fill="#f0a44b")
    d.ellipse(at(c - 4, 16) + at(c + 4, 25), fill="#20262e")
    return img.quantize(4)


for size in (192, 512):
    icon(size).save(os.path.join(HERE, "icon-%d.png" % size), optimize=True)
