#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate components/app_meter/ui/main.json, the Sound Meter scene.

Layout follows the confirmed docs/design/sound-mockup.png. MosaicoDots places
one dot cell at font_size / 10 px with half a cell of side bearing and puts the
6-row glyph block on the baseline (ascent = 0.8 em). Its icons are drawn in
pixels at font_size 100.

Scene structure (paint order):
  main_view     pages (page_flow, swipe left/right):
                  live_page     ring_00..59 on a 270 degree arc (30..110 dB),
                                warn_0..8 ticks (60..100 dB), scale labels,
                                "dB", level (white or orange), word (white or
                                orange), max/avg line
                  history_page  hist_RR_CC dot matrix (24 columns x 12 rows,
                                40..100 dB), axis labels, time over the warning
                settings drawer pulled up from the bottom edge (painted last)

Callbacks (action "call"):
  reset_stats       tap on the level number
  warn_down, warn_up            the Warn at buttons
  vibrate_toggle, rotate_toggle, dim_toggle   tap on a Settings row

It also writes meter_tables.h next to the ui folder: arrays of the generated
GSP setters for the repeated objects, indexed like the scene.

Usage: python3 make_meter_scene.py ../../components/app_meter/ui/main.json
"""

import json
import math
import os
import sys

SCREEN = 480
FONT = "fonts/MosaicoDots.ttf"
WHITE = "#FFFFFF"
ORANGE = "#FF4C00"          # brand orange, RGB (255, 76, 0)
GREY = "#969696"
DOT_IDLE = "#282828"        # must match COLOR_DOT_IDLE in app_meter

ICON_SIZE = 100             # icons are designed at this size
ICON_CENTRE_PX = 40         # arrow/button centre height above the baseline
ICON_ORIGIN_X = 50          # icon centre x inside its glyph

# Shared with app_meter.c through meter_tables.h.
RING_DOTS = 60
RING_LO_DB, RING_HI_DB = 30, 110
ARC_START_DEG, ARC_SPAN_DEG = 225, 270      # clockwise from 12 o'clock
WARN_LO_DB, WARN_HI_DB, WARN_STEP_DB = 60, 100, 5
WARN_TICKS = (WARN_HI_DB - WARN_LO_DB) // WARN_STEP_DB + 1
HIST_COLUMNS = 24           # = APP_LEVEL_COLUMNS
HIST_ROWS = 12
HIST_LO_DB, HIST_HI_DB = 40, 100

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
DIGITS = "0123456789"
LEVEL_CHARS = DIGITS + "-"
TEXT_CHARS = " -" + DIGITS + LETTERS
GLYPH = {"up": "\ue004", "ok": "\ue007", "switch_on": "\ue008", "switch_off": "\ue009"}

# --- live page ---
RING_RADIUS = 205
RING_DOT = 9
TICK_RADIUS = 226
TICK_DOT = 6
SCALE_RADIUS = 178
SCALE_SIZE = 24
UNIT_SIZE = 36
UNIT_INK_TOP = 98
LEVEL_SIZE = 150
LEVEL_INK_TOP = 146
WORD_SIZE = 44
WORD_INK_TOP = 262
STATS_SIZE = 32
STATS_INK_TOP = 316

# --- shared page furniture ---
TITLE_SIZE = 40
TITLE_INK_TOP = 66
PAGE_DOTS_Y = 402
PAGE_DOT = 8
PAGE_DOT_PITCH = 18
SWIPE_HINT_CENTRE_Y = 428

# --- history page ---
HIST_X0 = SCREEN / 2 - (HIST_COLUMNS - 1) * 15 / 2
HIST_PITCH_X = 15
HIST_Y_BOTTOM = 330
HIST_PITCH_Y = 16
HIST_DOT = 8
AXIS_SIZE = 24
AXIS_RIGHT = HIST_X0 - 14
OVER_SIZE = 32
OVER_INK_TOP = 352

# --- Settings drawer ---
SETTINGS_LABEL_SIZE = 36
SETTINGS_CAPTION_SIZE = 26
SETTINGS_TEXT_X = 50
SETTINGS_ROW_INK_TOPS = (104, 182, 260, 338)
SETTINGS_CAPTION_GAP = 12
SWITCH_SIZE = 100
SWITCH_CENTRE_X = 372
SETTINGS_ROW_PAD = 8
STEP_CENTRES_X = (292, 412)  # minus, plus
STEP_VALUE_X = 352
STEP_RING_RADIUS = 22
STEP_RING_DOTS = 16
STEP_SIGN_SIZE = 40
WARN_VALUE_SIZE = 44
# (callback/bind prefix, name, on caption, off caption) for the switch rows.
SWITCH_ROWS = (
    ("vibrate", "Vibrate", "When too loud", "Off"),
    ("rotate", "Auto-rotate", "Top stays on top", "Fixed upright"),
    ("dim", "Dim screen", "Follows board", "Always bright"),
)
VIBRATE_BLOCKED = "Off in Vibe Mode"
DONE_CENTRE_Y = 440
DONE_SIZE = 70


def cell(size):
    return size / 10


def ascent(size):
    return round(size * 0.8)


def glyph_height(size):
    return round(5 * cell(size) + cell(size) * 2 / 3)


def top_for_ink(ink_top, size):
    """Label top that puts the 6-row glyph block's first row at ink_top."""
    return ink_top + glyph_height(size) - ascent(size)


class Scene:
    def __init__(self):
        self.objects = []

    def add(self, obj, parent=None, hidden=False, visible_bind=False):
        obj.setdefault("parent", -1)
        if parent:
            obj["parent_name"] = parent
            obj.pop("parent")
        if hidden:
            obj["hidden"] = True
        if visible_bind:
            obj["bind"] = obj["name"]
            obj["bind_target"] = "visible"
        self.objects.append(obj)
        return obj


def label(name, x, y, w, size, color, text, charset, align="left", h=None):
    obj = {
        "type": "label", "x": round(x), "y": round(y), "w": round(w),
        "h": round(h if h is not None else size),
        "text": text, "font": FONT, "font_size": size, "fg_color": color,
        "text_align": align, "overflow": "clip", "font_charset": charset,
    }
    if name:
        obj["name"] = name
        obj["bind"] = name
    return obj


def text_at(name, ink_top, size, color, text, charset, x=30, w=SCREEN - 60, align="center"):
    return label(name, x, top_for_ink(ink_top, size), w, size, color, text, charset, align)


def icon(name, glyph, centre_x, top, color, h=ICON_SIZE, size=ICON_SIZE):
    """An icon label whose glyph centre lands on centre_x."""
    scale = size / ICON_SIZE
    obj = label(None, centre_x - ICON_ORIGIN_X * scale, top, size, size, color,
                GLYPH[glyph], GLYPH[glyph], h=h * scale)
    if name:
        obj["name"] = name
    return obj


def icon_top(centre_y, size=ICON_SIZE):
    return centre_y - (ascent(size) - ICON_CENTRE_PX * size / ICON_SIZE)


def dot(name, cx, cy, size, color=DOT_IDLE):
    obj = {"type": "container", "x": round(cx - size / 2), "y": round(cy - size / 2),
           "w": size, "h": size, "radius": size // 2, "bg_color": color}
    if name:
        obj.update({"name": name, "bind": name, "bind_target": "color"})
    return obj


def touch(area, events):
    """Invisible button over an area: labels are not input targets in GSP."""
    return {"type": "button", "x": round(area["x"]), "y": round(area["y"]),
            "w": round(area["w"]), "h": round(area["h"]),
            "bg_color": "#00000000", "press_feedback": False, "events": events}


def calls(*pairs):
    return [{"event": event, "action": "call", "target_name": target, **extra}
            for event, target, extra in pairs]


def boxed(scene, parent, name, hidden):
    """Full-screen container carrying visibility: a label binds one property."""
    box = f"{name}_box"
    scene.add({"type": "container", "name": box, "x": 0, "y": 0, "w": SCREEN, "h": SCREEN},
              parent, hidden=hidden, visible_bind=True)
    return box


def arc_point(db, radius):
    """Position of a level on the 270 degree arc."""
    frac = (db - RING_LO_DB) / (RING_HI_DB - RING_LO_DB)
    angle = math.radians(ARC_START_DEG + ARC_SPAN_DEG * frac)
    return SCREEN / 2 + radius * math.sin(angle), SCREEN / 2 - radius * math.cos(angle)


def page_dots(scene, parent, active, count=2):
    for k in range(count):
        cx = SCREEN / 2 + (k - (count - 1) / 2) * PAGE_DOT_PITCH
        scene.add(dot(None, cx, PAGE_DOTS_Y, PAGE_DOT, ORANGE if k == active else DOT_IDLE),
                  parent)


def page(scene, name, index):
    scene.add({"type": "layer", "name": name, "x": index * SCREEN, "y": 0,
               "w": SCREEN, "h": SCREEN, "bg_color": "#000000"}, "pages")


def live_page(scene):
    page(scene, "live_page", 0)
    for k in range(RING_DOTS):
        db = RING_LO_DB + (RING_HI_DB - RING_LO_DB) * k / (RING_DOTS - 1)
        x, y = arc_point(db, RING_RADIUS)
        scene.add(dot(f"ring_{k:02d}", x, y, RING_DOT), "live_page")
    for k in range(WARN_TICKS):
        x, y = arc_point(WARN_LO_DB + k * WARN_STEP_DB, TICK_RADIUS)
        scene.add(dot(f"warn_{k}", x, y, TICK_DOT, "#000000"), "live_page")
    for db, dx in ((RING_LO_DB, 10), (RING_HI_DB, -10)):
        x, y = arc_point(db, SCALE_RADIUS)
        text = str(db)
        scene.add(text_at(None, y - glyph_height(SCALE_SIZE) / 2, SCALE_SIZE, GREY, text, text,
                          x=x + dx - 40, w=80), "live_page")
    scene.add(text_at(None, UNIT_INK_TOP, UNIT_SIZE, GREY, "dB", "dB"), "live_page")
    for name, color, hidden in (("level", WHITE, False), ("level_hot", ORANGE, True)):
        box = boxed(scene, "live_page", name, hidden)
        scene.add(text_at(name, LEVEL_INK_TOP, LEVEL_SIZE, color, "--", LEVEL_CHARS), box)
    for name, color, hidden in (("word", WHITE, False), ("word_hot", ORANGE, True)):
        box = boxed(scene, "live_page", name, hidden)
        scene.add(text_at(name, WORD_INK_TOP, WORD_SIZE, color, "Starting", TEXT_CHARS,
                          x=70, w=SCREEN - 140), box)
    scene.add(text_at("stats", STATS_INK_TOP, STATS_SIZE, GREY, " ", TEXT_CHARS, x=80,
                      w=SCREEN - 160), "live_page")
    page_dots(scene, "live_page", 0)
    # Tap the number to start Max and Avg again.
    top = LEVEL_INK_TOP - 20
    scene.add(touch({"x": 110, "y": top, "w": SCREEN - 220,
                     "h": glyph_height(LEVEL_SIZE) + 40},
                    calls(("click", "reset_stats", {}))), "live_page")


def history_page(scene):
    page(scene, "history_page", 1)
    scene.add(text_at(None, TITLE_INK_TOP, TITLE_SIZE, GREY, "Last 2 min", "Last 2 min"),
              "history_page")
    for r in range(HIST_ROWS):
        for c in range(HIST_COLUMNS):
            scene.add(dot(f"hist_{r:02d}_{c:02d}", HIST_X0 + c * HIST_PITCH_X,
                          HIST_Y_BOTTOM - r * HIST_PITCH_Y, HIST_DOT), "history_page")
    for db, row in ((HIST_HI_DB, HIST_ROWS - 1), (HIST_LO_DB, 0)):
        centre_y = HIST_Y_BOTTOM - row * HIST_PITCH_Y
        scene.add(text_at(None, centre_y - glyph_height(AXIS_SIZE) / 2, AXIS_SIZE, GREY,
                          str(db), DIGITS, x=AXIS_RIGHT - 60, w=60, align="right"),
                  "history_page")
    scene.add(text_at("over", OVER_INK_TOP, OVER_SIZE, GREY, " ", TEXT_CHARS, x=70,
                      w=SCREEN - 140), "history_page")
    page_dots(scene, "history_page", 1)


def row_geometry(ink_top):
    caption_ink_top = ink_top + glyph_height(SETTINGS_LABEL_SIZE) + SETTINGS_CAPTION_GAP
    ink_bottom = caption_ink_top + glyph_height(SETTINGS_CAPTION_SIZE)
    return caption_ink_top, ink_bottom, (ink_top + ink_bottom) / 2


def step_button(scene, centre_x, centre_y, sign, callback):
    for k in range(STEP_RING_DOTS):
        a = 2 * math.pi * k / STEP_RING_DOTS
        scene.add(dot(None, centre_x + STEP_RING_RADIUS * math.cos(a),
                      centre_y + STEP_RING_RADIUS * math.sin(a), 4, ORANGE), "settings")
    size = STEP_SIGN_SIZE
    # The label's left bearing is half a cell; shift by it so the ink centres.
    scene.add(text_at(None, centre_y - glyph_height(size) / 2, size, ORANGE, sign, sign,
                      x=centre_x - 30 + cell(size) / 2, w=60), "settings")
    pad = STEP_RING_RADIUS + 10
    scene.add(touch({"x": centre_x - pad, "y": centre_y - pad, "w": 2 * pad, "h": 2 * pad},
                    calls(("click", callback, {}))), "settings")


def settings_drawer(scene):
    """Full-screen drawer pulled up from the bottom edge, painted over the pages."""
    scene.add({"type": "drawer", "name": "settings", "x": 0, "y": 0, "w": SCREEN,
               "h": SCREEN, "edge": "bottom", "open": False, "bg_color": "#000000"},
              "main_view")
    scene.add(text_at(None, TITLE_INK_TOP - 26, TITLE_SIZE, GREY, "Settings", "Settings"),
              "settings")
    names = ["Warn at"] + [row[1] for row in SWITCH_ROWS]
    name_chars = "".join(sorted(set("".join(names))))
    captions = ["Level in dB", VIBRATE_BLOCKED] + [c for row in SWITCH_ROWS for c in row[2:]]
    caption_chars = "".join(sorted(set("".join(captions))))
    text_w = 240

    def row_text(ink_top, name):
        scene.add(label(None, SETTINGS_TEXT_X, top_for_ink(ink_top, SETTINGS_LABEL_SIZE),
                        text_w, SETTINGS_LABEL_SIZE, WHITE, name, name_chars), "settings")

    def caption(ink_top, name, text, color, hidden, bind=True):
        obj = label(None, SETTINGS_TEXT_X, top_for_ink(ink_top, SETTINGS_CAPTION_SIZE), text_w,
                    SETTINGS_CAPTION_SIZE, color, text, caption_chars)
        if bind:
            obj["name"] = name
        scene.add(obj, "settings", hidden=hidden, visible_bind=bind)

    # Warn at: a stepper, 60..100 dB in 5 dB steps.
    ink_top = SETTINGS_ROW_INK_TOPS[0]
    caption_ink_top, _, centre_y = row_geometry(ink_top)
    row_text(ink_top, "Warn at")
    caption(caption_ink_top, None, "Level in dB", ORANGE, False, bind=False)
    step_button(scene, STEP_CENTRES_X[0], centre_y, "-", "warn_down")
    step_button(scene, STEP_CENTRES_X[1], centre_y, "+", "warn_up")
    scene.add(text_at("warn_value", centre_y - glyph_height(WARN_VALUE_SIZE) / 2,
                      WARN_VALUE_SIZE, WHITE, "85", DIGITS, x=STEP_VALUE_X - 40, w=80),
              "settings")

    scale = SWITCH_SIZE / ICON_SIZE
    for (prefix, name, on_text, off_text), ink_top in zip(SWITCH_ROWS,
                                                         SETTINGS_ROW_INK_TOPS[1:]):
        caption_ink_top, ink_bottom, centre_y = row_geometry(ink_top)
        row_text(ink_top, name)
        switch_top = centre_y - (ascent(ICON_SIZE) - ICON_CENTRE_PX) * scale
        for state, color, text, hidden in (("on", ORANGE, on_text, False),
                                           ("off", GREY, off_text, True)):
            scene.add(icon(f"{prefix}_{state}", f"switch_{state}", SWITCH_CENTRE_X, switch_top,
                           color, size=SWITCH_SIZE), "settings", hidden=hidden,
                      visible_bind=True)
            caption(caption_ink_top, f"{prefix}_{state}_caption", text, color, hidden)
        if prefix == "vibrate":
            caption(caption_ink_top, "vibrate_blocked_caption", VIBRATE_BLOCKED, GREY, True)
        row_area = {"x": SETTINGS_TEXT_X - 10, "y": ink_top - SETTINGS_ROW_PAD,
                    "w": SCREEN - 2 * (SETTINGS_TEXT_X - 10),
                    "h": ink_bottom - ink_top + 2 * SETTINGS_ROW_PAD}
        scene.add(touch(row_area, calls(("click", f"{prefix}_toggle", {}))), "settings")

    done = icon(None, "ok", SCREEN / 2, icon_top(DONE_CENTRE_Y, DONE_SIZE), ORANGE,
                size=DONE_SIZE)
    scene.add(done, "settings")
    scene.add(touch(done, [{"event": "click", "action": "drawer_close",
                            "target_name": "settings", "animated": True}]), "settings")


def main(output):
    scene = Scene()
    scene.add({"type": "container", "x": 0, "y": 0, "w": SCREEN, "h": SCREEN,
               "bg_color": "#000000"})
    scene.add({"type": "container", "name": "main_view", "x": 0, "y": 0,
               "w": SCREEN, "h": SCREEN})
    scene.add({"type": "page_flow", "name": "pages", "x": 0, "y": 0, "w": SCREEN,
               "h": SCREEN, "page_count": 2, "selected": 0, "axis": "horizontal",
               "cyclic": False, "bar_height": 0,
               "pages": ["live_page", "history_page"]}, "main_view")
    live_page(scene)
    history_page(scene)
    # Hint for the Settings drawer, which opens with a pull from the bottom edge.
    hint = icon(None, "up", SCREEN / 2, icon_top(SWIPE_HINT_CENTRE_Y, 60), GREY, h=80, size=60)
    scene.add(hint, "main_view")
    settings_drawer(scene)
    document = {
        "screen": "meter", "w": SCREEN, "h": SCREEN, "screen_bg": "#000000",
        "font": FONT, "default_font_size": WORD_SIZE, "swipe": False,
        "objects": scene.objects,
    }
    with open(output, "w", encoding="utf-8") as fh:
        json.dump(document, fh, indent=1, ensure_ascii=False)
        fh.write("\n")


def setter(name, kind):
    return f"gsp_meter_{name}_set_{kind}"


def tables(path):
    def table(ctype, cname, names, kind, per_line=2):
        rows = [", ".join(setter(n, kind) for n in names[i:i + per_line])
                for i in range(0, len(names), per_line)]
        return [f"static const {ctype} {cname}[] = {{"] + [f"    {r}," for r in rows] + ["};", ""]

    lines = [
        "// SPDX-License-Identifier: Apache-2.0",
        "// Generated by tools/dotfont/make_meter_scene.py. Do not edit.",
        "// Generated GSP setters for the scene's repeated objects; include once.",
        "#pragma once",
        "",
        '#include "bundle_gsp.h"',
        "",
        "typedef esp_gsp_err_t (*meter_color_fn)(esp_gsp_handle_t, uint32_t);",
        "",
        f"#define METER_RING_DOTS {RING_DOTS}",
        f"#define METER_RING_LO_DB {RING_LO_DB}",
        f"#define METER_RING_HI_DB {RING_HI_DB}",
        f"#define METER_WARN_TICKS {WARN_TICKS}",
        f"#define METER_WARN_LO_DB {WARN_LO_DB}",
        f"#define METER_WARN_HI_DB {WARN_HI_DB}",
        f"#define METER_WARN_STEP_DB {WARN_STEP_DB}",
        f"#define METER_HIST_COLUMNS {HIST_COLUMNS}",
        f"#define METER_HIST_ROWS {HIST_ROWS}",
        f"#define METER_HIST_LO_DB {HIST_LO_DB}",
        f"#define METER_HIST_HI_DB {HIST_HI_DB}",
        "",
    ]
    lines += table("meter_color_fn", "RING_SET", [f"ring_{k:02d}" for k in range(RING_DOTS)],
                   "color_rgb888")
    lines += table("meter_color_fn", "WARN_SET", [f"warn_{k}" for k in range(WARN_TICKS)],
                   "color_rgb888")
    lines += table("meter_color_fn", "HIST_SET",
                   [f"hist_{r:02d}_{c:02d}" for r in range(HIST_ROWS)
                    for c in range(HIST_COLUMNS)], "color_rgb888")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
    tables(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "..", "meter_tables.h"))
