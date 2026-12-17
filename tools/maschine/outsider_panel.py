#!/usr/bin/env python3
# outSIDer - SID synthesizer
# Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Draws the pictures for the outSIDer PANEL page on Maschine+ (Maschine Plus Lab,
# "Add a plug-in panel"):
#
#   outsider-background-left.png   480 x 237   blocks, logo, sequencer band, knob labels
#   outsider-background-right.png  480 x 237   block logo, knob labels
#   outsider-knob.png              66 x 4224   64 frames of 66 x 66, 270 degrees
#
# Geometry from PanelPage.lua: knob centres at x = 60/180/300/420, y = 124;
# value windows 80 x 24 at y = 192 (all in background coordinates).
#
#   python3 outsider_panel.py <output folder>
# Needs cairocffi and the Montserrat font (resources/Montserrat-*.ttf installed for fontconfig).

import math
import random
import sys
from pathlib import Path

import cairocffi as cairo

W, H = 480, 237
KNOB_X = [60, 180, 300, 420]
KNOB_Y = 124
VALUE_Y, VALUE_W, VALUE_H = 192, 80, 24
FRAMES, FRAME = 64, 66

BG = (0x0d, 0x0d, 0x0d)
TEXT = (0xed, 0xed, 0xed)
DIM = (0x8e, 0x8e, 0x8e)
ACCENT = (0xe8, 0x95, 0x4a)
TRACK = (0x27, 0x27, 0x27)

# C64 palette (Pepto)
C64 = {
    "red": "68372B", "cyan": "70A4B2", "purple": "6F3D86", "green": "588D43", "blue": "352879",
    "yellow": "B8C76F", "orange": "6F4F25", "brown": "433900", "lightred": "9A6759", "darkgrey": "444444",
    "grey": "6C6C6C", "lightgreen": "9AD284", "lightblue": "6C5EB5", "lightgrey": "959595",
}


def rgb(c):
    if isinstance(c, str):
        c = (int(c[0:2], 16), int(c[2:4], 16), int(c[4:6], 16))
    return tuple(v / 255.0 for v in c)


def rounded(ctx, x, y, w, h, r):
    ctx.new_sub_path()
    ctx.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    ctx.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    ctx.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    ctx.arc(x + r, y + r, r, math.pi, 1.5 * math.pi)
    ctx.close_path()


def font(ctx, size, bold=True):
    ctx.select_font_face("Montserrat", cairo.FONT_SLANT_NORMAL,
                         cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
    ctx.set_font_size(size)


def text_width(ctx, s, tracking=0.0):
    return ctx.text_extents(s)[4] + tracking * max(0, len(s) - 1)


def draw_text(ctx, s, x, y, colour, tracking=0.0, align="left", alpha=1.0):
    w = text_width(ctx, s, tracking)
    if align == "center":
        x -= w / 2
    elif align == "right":
        x -= w
    ctx.set_source_rgba(*rgb(colour), alpha)
    for ch in s:
        ctx.move_to(x, y)
        ctx.show_text(ch)
        x += ctx.text_extents(ch)[4] + tracking


def blocks(ctx, y, h, row):
    for x, w, c in row:
        rounded(ctx, x, y, w, h, 3)
        ctx.set_source_rgb(*rgb(C64[c]))
        ctx.fill()


def knob_furniture(ctx, labels):
    """Labels under the knobs and the value windows (the page writes the values into them)."""
    font(ctx, 11.5)
    for x, label in zip(KNOB_X, labels):
        draw_text(ctx, label, x, 176, DIM, tracking=1.4, align="center")
        rounded(ctx, x - VALUE_W / 2, VALUE_Y, VALUE_W, VALUE_H, VALUE_H / 2)
        ctx.set_source_rgb(*rgb((0x1a, 0x1a, 0x1a)))
        ctx.fill_preserve()
        ctx.set_source_rgb(*rgb((0x2c, 0x2c, 0x2c)))
        ctx.set_line_width(1)
        ctx.stroke()


def sequencer_band(ctx):
    """Waveform sequencer rows running diagonally across the display, faint behind the logo."""
    random.seed(64)
    waves = ["PUL", "TRI", "NOI", "SAW", "41", "81", "40", "11", "21", "80"]
    notes = ["C-3", "+12", "C-6", "+7", "+0", "-12", "C-5", "+3", "-5", "+5"]
    font(ctx, 10.5, bold=False)
    ctx.save()
    ctx.translate(0, 72)
    ctx.transform(cairo.Matrix(1, math.tan(math.radians(-3.2)), 0, 1, 0, 0))
    step = 1
    for r, base in enumerate([0.30, 0.40, 0.24]):
        y = -12 + r * 13
        x = 14
        while x < W:
            cell = f"{step:02d} {random.choice(waves)} {random.choice(notes)} \u25a0"
            step = step % 32 + 1
            cw = text_width(ctx, cell) + 14
            centre = x + cw / 2
            # faint behind the logo (x 140..340), full at the sides, the right side as bright as the left
            d = min(1.0, abs(centre - 240) / 110.0)
            alpha = base * (0.15 + 0.85 * d * d)
            colour = ACCENT if r == 1 else DIM
            draw_text(ctx, cell, x, y, colour, alpha=alpha)
            x += cw
    ctx.restore()


def background_left(path):
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    ctx = cairo.Context(surf)
    ctx.set_source_rgb(*rgb(BG))
    ctx.paint()

    sequencer_band(ctx)

    blocks(ctx, 6, 11, [(18, 70, "red"), (92, 46, "lightred"), (142, 96, "orange"), (242, 40, "yellow"),
                        (286, 84, "lightgreen"), (374, 88, "green")])
    blocks(ctx, 21, 11, [(18, 40, "cyan"), (62, 110, "lightblue"), (176, 58, "blue"), (238, 92, "purple"),
                         (334, 44, "lightgrey"), (382, 80, "grey")])

    # logo: out SID er, SID in the accent colour
    font(ctx, 34)
    parts = [("out", TEXT), ("SID", ACCENT), ("er", TEXT)]
    total = sum(text_width(ctx, p) for p, _ in parts) + 2 * 0.8
    x = (W - total) / 2
    for p, c in parts:
        draw_text(ctx, p, x, 72, c)
        x += text_width(ctx, p) + 0.8

    knob_furniture(ctx, ["CUTOFF", "RESONANCE", "ATTACK", "DECAY"])
    surf.write_to_png(str(path))


def background_right(path):
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    ctx = cairo.Context(surf)
    ctx.set_source_rgb(*rgb(BG))
    ctx.paint()

    # block logo: Particular (light on dark) and Sound (dark on light) as blocks among the C64 colours
    y, h = 10, 22
    blocks(ctx, y, h, [(18, 62, "purple"), (84, 70, "green")])
    rounded(ctx, 158, y, 92, h, 3)
    ctx.set_source_rgb(*rgb((0x26, 0x26, 0x26)))
    ctx.fill()
    rounded(ctx, 254, y, 66, h, 3)
    ctx.set_source_rgb(*rgb((0xd9, 0xd9, 0xd9)))
    ctx.fill()
    font(ctx, 14)
    draw_text(ctx, "Particular", 204, y + 16, TEXT, align="center")
    draw_text(ctx, "Sound", 287, y + 16, (0x11, 0x11, 0x11), align="center")
    blocks(ctx, y, h, [(324, 56, "lightblue"), (384, 78, "lightgreen")])

    font(ctx, 10, bold=False)
    draw_text(ctx, "SID 6581 \u00b7 8580 SYNTHESIZER \u00b7 v0.8", 240, 62, DIM, tracking=1.2, align="center", alpha=0.8)

    knob_furniture(ctx, ["SUSTAIN", "RELEASE", "PULSE WIDTH", "VOLUME"])
    surf.write_to_png(str(path))


def knob_strip(path):
    """64 frames, 270 degrees, the plug-in's knob: track, orange value arc, dark body, white pointer."""
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, FRAME, FRAME * FRAMES)
    ctx = cairo.Context(surf)
    start, end = math.radians(135), math.radians(405)    # cairo: 0 = 3 o'clock, clockwise
    for i in range(FRAMES):
        pos = i / (FRAMES - 1)
        cx, cy = FRAME / 2, FRAME * i + FRAME / 2
        r = 30
        lw = 4.0
        ctx.set_line_cap(cairo.LINE_CAP_ROUND)
        ctx.set_line_width(lw)
        ctx.new_path()
        ctx.arc(cx, cy, r, start, end)
        ctx.set_source_rgb(*rgb(TRACK))
        ctx.stroke()
        a = start + pos * (end - start)
        if pos > 0.001:
            ctx.new_path()
            ctx.arc(cx, cy, r, start, a)
            ctx.set_source_rgb(*rgb(ACCENT))
            ctx.stroke()
        br = r - lw - 5
        grad = cairo.LinearGradient(cx, cy - br, cx, cy + br)
        grad.add_color_stop_rgb(0, *rgb((0x2a, 0x2a, 0x2a)))
        grad.add_color_stop_rgb(1, *rgb((0x16, 0x16, 0x16)))
        ctx.new_path()
        ctx.arc(cx, cy, br, 0, 2 * math.pi)
        ctx.set_source(grad)
        ctx.fill_preserve()
        ctx.set_source_rgb(*rgb((0x33, 0x33, 0x33)))
        ctx.set_line_width(1)
        ctx.stroke()
        # pointer
        ctx.save()
        ctx.translate(cx, cy)
        ctx.rotate(a + math.pi / 2)
        rounded(ctx, -1.5, -br + 3, 3, br * 0.48, 1.5)
        ctx.set_source_rgb(*rgb(TEXT))
        ctx.fill()
        ctx.restore()
    surf.write_to_png(str(path))


def promo(path, scale=4):
    """The start picture without knobs (for the manual and promotion), scale x 480 x 237."""
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W * scale, H * scale)
    ctx = cairo.Context(surf)
    ctx.scale(scale, scale)
    ctx.set_source_rgb(*rgb(BG))
    ctx.paint()

    # sequencer band behind everything, centred on the logo
    ctx.save()
    ctx.translate(0, 46)
    sequencer_band(ctx)
    ctx.restore()

    blocks(ctx, 10, 16, [(18, 70, "red"), (92, 46, "lightred"), (142, 96, "orange"), (242, 40, "yellow"),
                         (286, 84, "lightgreen"), (374, 88, "green")])
    blocks(ctx, 30, 16, [(18, 40, "cyan"), (62, 110, "lightblue"), (176, 58, "blue"), (238, 92, "purple"),
                         (334, 44, "lightgrey"), (382, 80, "grey")])

    font(ctx, 40)
    parts = [("out", TEXT), ("SID", ACCENT), ("er", TEXT)]
    total = sum(text_width(ctx, p) for p, _ in parts) + 2 * 0.8
    x = (W - total) / 2
    for p, c in parts:
        draw_text(ctx, p, x, 118, c)
        x += text_width(ctx, p) + 0.8
    font(ctx, 10.5, bold=False)
    draw_text(ctx, "SID 6581 \u00b7 8580 SYNTHESIZER", 240, 138, DIM, tracking=1.4, align="center")

    blocks(ctx, 172, 20, [(18, 104, "darkgrey"), (126, 36, "lightred"), (166, 78, "cyan"), (248, 100, "orange"),
                          (352, 110, "yellow")])
    y, h = 196, 20
    blocks(ctx, y, h, [(18, 62, "purple"), (84, 70, "green")])
    rounded(ctx, 158, y, 92, h, 3)
    ctx.set_source_rgb(*rgb((0x26, 0x26, 0x26)))
    ctx.fill()
    rounded(ctx, 254, y, 66, h, 3)
    ctx.set_source_rgb(*rgb((0xd9, 0xd9, 0xd9)))
    ctx.fill()
    font(ctx, 13.5)
    draw_text(ctx, "Particular", 204, y + 14.5, TEXT, align="center")
    draw_text(ctx, "Sound", 287, y + 14.5, (0x11, 0x11, 0x11), align="center")
    blocks(ctx, y, h, [(324, 56, "lightblue"), (384, 78, "lightgreen")])
    surf.write_to_png(str(path))


if __name__ == "__main__":
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    out.mkdir(parents=True, exist_ok=True)
    background_left(out / "outsider-background-left.png")
    background_right(out / "outsider-background-right.png")
    knob_strip(out / "outsider-knob.png")
    promo(out / "outsider-start-screen.png")
    print("written to", out)
