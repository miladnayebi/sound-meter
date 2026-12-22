#!/usr/bin/env python3
"""Sound Meter design mockup: four 480x480 screens in the dotted style.

Usage: python3 make_mockup.py ../../docs/design/sound-mockup.png (needs Pillow)
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dotmockup as mk  # noqa: E402  (dot font, canvas, finish)

W, dot, text, canvas, finish = mk.W, mk.dot, mk.text, mk.canvas, mk.finish
WHITE, ORANGE, GREY, DIM = mk.WHITE, mk.ORANGE, mk.GREY, mk.DIM

DB_LO, DB_HI = 30, 110          # ring scale
WARN = 85
RING_DOTS = 60
ARC_START, ARC_SPAN = 225, 270   # degrees clockwise from 12 o'clock; gap at the bottom


def ring_pos(k, n=RING_DOTS, r=205):
    a = math.radians(ARC_START + ARC_SPAN * k / (n - 1))
    return 240 + r * math.sin(a), 240 - r * math.cos(a)


def db_to_k(db):
    return round((db - DB_LO) / (DB_HI - DB_LO) * (RING_DOTS - 1))


def ring(d, level, peak, warn=WARN):
    kl, kp, kw = db_to_k(level), db_to_k(peak), db_to_k(warn)
    for k in range(RING_DOTS):
        x, y = ring_pos(k)
        if k <= kl:
            c, r = (ORANGE if k >= kw else WHITE), 5
        elif k == kp:
            c, r = (ORANGE if k >= kw else WHITE), 5
        else:
            c, r = DIM, 2.6
        dot(d, x, y, r, c)
    # warning tick just outside the ring
    x, y = ring_pos(kw, r=224)
    dot(d, x, y, 3, ORANGE)
    # scale labels at the ends
    x, y = ring_pos(0, r=180)
    text(d, "30", x + 6, y - 6, 2.5, GREY, "c")
    x, y = ring_pos(RING_DOTS - 1, r=180)
    text(d, "110", x - 8, y - 6, 2.5, GREY, "c")


def page_dots(d, active, n=2):
    for k in range(n):
        dot(d, 240 - (n - 1) * 9 + k * 18, 414, 4, ORANGE if k == active else DIM)


def screen_live():
    im, d = canvas()
    ring(d, 62, 74)
    text(d, "dB", 240, 98, 4, GREY, "c")
    text(d, "62", 240, 150, 17, WHITE, "c")
    text(d, "Conversation", 240, 270, 4.5, WHITE, "c")
    text(d, "Max 74  Avg 58", 240, 318, 3.5, GREY, "c")
    page_dots(d, 0)
    dot(d, 240, 440, 2, GREY)
    return finish(im)


def screen_loud():
    im, d = canvas()
    ring(d, 91, 96)
    text(d, "dB", 240, 98, 4, GREY, "c")
    text(d, "91", 240, 150, 17, ORANGE, "c")
    text(d, "Too loud", 240, 270, 4.5, ORANGE, "c")
    text(d, "Max 96  Avg 82", 240, 318, 3.5, GREY, "c")
    page_dots(d, 0)
    return finish(im)


HISTORY = [48, 50, 52, 61, 66, 63, 58, 55, 54, 70, 88, 92, 86, 74, 64, 60, 57, 55, 52, 50,
           49, 51, 60, 62]


def screen_history():
    im, d = canvas()
    text(d, "Last 2 min", 240, 58, 4, GREY, "c")
    cols, rows = len(HISTORY), 12
    x0, pitch, ybot, ystep = 240 - (cols - 1) * 7.5, 15, 330, 16
    kw = round((WARN - 40) / (100 - 40) * (rows - 1))
    for c, db in enumerate(HISTORY):
        lit = round((db - 40) / (100 - 40) * (rows - 1))
        for r in range(rows):
            x, y = x0 + c * pitch, ybot - r * ystep
            if r <= lit:
                dot(d, x, y, 4, ORANGE if r >= kw else WHITE)
            else:
                dot(d, x, y, 1.8, DIM)
    # warning line label
    text(d, "85", x0 - 34, ybot - kw * ystep - 6, 2.5, ORANGE, "c")
    text(d, "40", x0 - 34, ybot - 6, 2.5, GREY, "c")
    text(d, "Over 85: 15 s", 240, 360, 3.5, GREY, "c")
    page_dots(d, 1)
    return finish(im)


def switch(d, x, y, on):
    w, h = 96, 44
    d.rounded_rectangle([(x - w / 2) * 3, (y - h / 2) * 3, (x + w / 2) * 3, (y + h / 2) * 3],
                        22 * 3, outline=ORANGE if on else GREY, width=6)
    cx = x + (w / 2 - 22) * (1 if on else -1)
    for i in range(-2, 3):
        for j in range(-2, 3):
            if i * i + j * j <= 5:
                dot(d, cx + i * 6, y + j * 6, 2.4, ORANGE if on else GREY)


def stepper(d, x, y, value):
    for sx, sign in ((x - 58, "-"), (x + 58, "+")):
        d.ellipse([(sx - 20) * 3, (y - 20) * 3, (sx + 20) * 3, (y + 20) * 3], outline=ORANGE, width=5)
        text(d, sign, sx + 1, y - 9, 3.5, ORANGE, "c")
    text(d, value, x, y - 15, 5, WHITE, "c")


def screen_settings():
    im, d = canvas()
    text(d, "Settings", 240, 40, 4, GREY, "c")
    rows = [("Warn at", "Level in dB", None, "85"),
            ("Vibrate", "When too loud", True, None),
            ("Auto-rotate", "Top stays on top", True, None),
            ("Dim screen", "Follows board", True, None)]
    for k, (title, sub, on, val) in enumerate(rows):
        y = 112 + k * 76
        text(d, title, 50, y - 18, 4, WHITE)
        text(d, sub, 50, y + 16, 2.8, ORANGE if (on or val) else GREY)
        if val:
            stepper(d, 372, y, val)
        else:
            switch(d, 384, y, on)
    return finish(im)


def main(out):
    shots = [screen_live(), screen_loud(), screen_history(), screen_settings()]
    labels = ["1  Live: ring = level, lone dot = peak", "2  Over the warning level",
              "3  Swipe: last 2 minutes", "4  Swipe up: Settings"]
    gap = 24
    sheet = Image.new("RGB", (W * 4 + gap * 5, W + gap * 2 + 40), (22, 22, 22))
    dd = ImageDraw.Draw(sheet)
    for k, s in enumerate(shots):
        x = gap + k * (W + gap)
        sheet.paste(s, (x, gap))
        dd.text((x + 4, W + gap + 10), labels[k], fill=(200, 200, 200))
    sheet.save(out)


if __name__ == "__main__":
    main(sys.argv[1])
