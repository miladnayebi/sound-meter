#!/usr/bin/env python3
"""Drawing helpers for the design mockups: the dot font, dots, text, the round
canvas. Imported by make_mockup.py."""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

FONT_SRC = Path(__file__).resolve().parents[1] / "dotfont/make_dotfont.py"
src = open(FONT_SRC).read()
i = src.index("GLYPHS = {")
ns = {}
exec(src[i:src.index("}", i) + 1], ns)
G = dict(ns["GLYPHS"])
G["°"] = [0x0C, 0x12, 0x12, 0x0C, 0x00, 0x00]
G["%"] = [0x19, 0x1A, 0x04, 0x08, 0x13, 0x03]
G[":"] = [0x00, 0x04, 0x00, 0x00, 0x04, 0x00]
G["/"] = [0x01, 0x02, 0x04, 0x08, 0x10, 0x00]
G["."] = [0x00, 0x00, 0x00, 0x00, 0x00, 0x04]
G[" "] = [0] * 6

W = 480
SS = 3  # supersampling
BG = (0, 0, 0)
WHITE = (245, 245, 245)
ORANGE = (255, 90, 20)
GREY = (120, 120, 120)
DIM = (55, 55, 55)


def dot(d, x, y, r, c):
    d.ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS], fill=c)


def glyph_w(ch):
    return 6 if ch in G else 6


def text_width(s, pitch):
    return len(s) * 6 * pitch - pitch


def text(d, s, x, y, pitch, c, anchor="l"):
    """y is the top of the 6-row glyph."""
    if anchor == "c":
        x -= text_width(s, pitch) / 2
    elif anchor == "r":
        x -= text_width(s, pitch)
    r = pitch / 3
    for ch in s:
        rows = G.get(ch, G["?"])
        for ry, bits in enumerate(rows):
            for cx in range(5):
                if bits & (1 << (4 - cx)):
                    dot(d, x + cx * pitch + pitch / 2, y + ry * pitch + pitch / 2, r, c)
        x += 6 * pitch


# Dotted pictograms; '#' white, 'o' orange, '.' grey.
ICONS = {
    "cloud": [
        "......###.......",
        "....##...##.....",
        "...#.......#....",
        "..#.........###.",
        ".#.............#",
        "#..............#",
        "#..............#",
        ".##############.",
    ],
    "sun_cloud": [
        "...o..o.........",
        "o.oooooo.o......",
        "..ooooooo.......",
        "ooooo###oo......",
        "..o##...##......",
        "o#........###...",
        "#............#..",
        "#.............#.",
        ".#############..",
    ],
    "rain": [
        ".....###......",
        "...##...##....",
        "..#.......###.",
        ".#...........#",
        "#............#",
        ".############.",
        "..............",
        "..o...o...o...",
        ".o...o...o....",
        "..............",
        "...o...o...o..",
    ],
    "sun": [
        "....o..o....",
        "o..........o",
        "...oooooo...",
        "..oooooooo..",
        "o.oooooooo.o",
        "..oooooooo..",
        "..oooooooo..",
        "o.oooooooo.o",
        "..oooooooo..",
        "...oooooo...",
        "o..........o",
        "....o..o....",
    ],
}
ICON_COL = {"#": WHITE, "o": ORANGE, ".": None}


def icon(d, name, cx, cy, pitch):
    rows = ICONS[name]
    h, w = len(rows), max(len(r) for r in rows)
    x0, y0 = cx - (w - 1) * pitch / 2, cy - (h - 1) * pitch / 2
    for ry, row in enumerate(rows):
        for rx, ch in enumerate(row):
            c = ICON_COL.get(ch)
            if c:
                dot(d, x0 + rx * pitch, y0 + ry * pitch, pitch / 3, c)


def canvas():
    im = Image.new("RGB", (W * SS, W * SS), BG)
    return im, ImageDraw.Draw(im)


def finish(im):
    im = im.resize((W, W), Image.LANCZOS)
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, W - 1], 60, fill=255)
    out = Image.new("RGB", (W, W), (40, 40, 40))
    out.paste(im, (0, 0), mask)
    return out


def page_dots(d, active):
    for k in range(3):
        dot(d, 222 + k * 18, 414, 4, ORANGE if k == active else DIM)


# --- data (Berlin, today's real Open-Meteo reply, rounded) -----------------
HOURS = ["15", "16", "17", "18", "19", "20", "21", "22", "23", "00", "01", "02"]
TEMPS = [3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2]
TEMPS = [3.3, 2.8, 2.6, 2.3, 1.6, 1.8, 1.9, 2.0, 2.2, 2.3, 2.4, 2.4]
RAIN = [0, 0, 0, 5, 10, 30, 60, 55, 20, 10, 0, 0]
