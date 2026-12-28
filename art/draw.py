#!/usr/bin/env python3
"""Draws the logo, icons and banners. Needs rsvg-convert, fontTools and the URW Gothic font (fonts-urw-base35)."""
import subprocess
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
FONT = TTFont("/usr/share/fonts/opentype/urw-base35/URWGothic-Demi.otf")
NIGHT, CREAM = "#14232b", "#fbeed3"
RINGS = ((22, "#a8433a"), (15, "#e58440"), (8, "#ffd27a"))


def mark(x, y, scale):
    """Three half circles that form a D: the setting sun, and three consoles around one save. 48 units wide."""
    arcs = "".join(f'<path d="M13,{24 - r} A{r},{r} 0 0 1 13,{24 + r} Z" fill="{color}"/>' for r, color in RINGS)
    return f'<g transform="translate({x},{y}) scale({scale})">{arcs}</g>'


def word(x, y, size, color=CREAM, words="Dusksync", spacing=-.02):
    """Text as outlines, so that it looks the same without the font."""
    glyphs, names, scale = FONT.getGlyphSet(), FONT.getBestCmap(), size / FONT["head"].unitsPerEm
    paths, cursor = "", 0
    for char in words:
        pen = SVGPathPen(glyphs, ntos=lambda v: f"{v:.0f}")
        glyphs[names[ord(char)]].draw(pen)
        paths += f'<path transform="translate({cursor:.0f})" d="{pen.getCommands()}"/>'
        cursor += glyphs[names[ord(char)]].width + spacing * FONT["head"].unitsPerEm
    return f'<g transform="translate({x},{y}) scale({scale:.5f},{-scale:.5f})" fill="{color}">{paths}</g>'


def svg(width, height, body, background=NIGHT, radius=0):
    base = f'<rect width="{width}" height="{height}" rx="{radius}" fill="{background}"/>' if background else ""
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}">{base}{body}</svg>\n'


def png(name, width, height, body):
    subprocess.run(["rsvg-convert", "-w", str(width), "-h", str(height), "-o", ROOT / name],
                   input=svg(width, height, body).encode(), check=True)


(ROOT / "art/icon.svg").write_text(svg(48, 48, mark(0, 0, 1), radius=9))
(ROOT / "art/logo.svg").write_text(svg(400, 128, mark(24, 22, 1.75) + word(116, 80, 58), radius=16))
png("consoles/3ds/icon.png", 48, 48, mark(0, 0, 1))
png("consoles/3ds/banner.png", 256, 128, mark(14, 34, 1.25) + word(78, 75, 34))
png("consoles/wii/icon.png", 128, 48, mark(1, 4, .83) + word(41, 30, 18))
png("consoles/wii-channel/icon.png", 112, 44, mark(0, 5, .72) + word(35, 27, 15.5))
png("consoles/wii-channel/logo.png", 448, 144, mark(8, 20, 2.2) + word(130, 91, 66))
png("consoles/switch/res/icon.png", 256, 256, mark(0, 0, 256 / 48))
png("consoles/switch/res/banner.png", 1280, 365, mark(570, 34, 4) + word(780, 164, 98))  # buttons at the left, fades below
png("art/social.png", 1280, 640, mark(120, 140, 7.5) + word(500, 385, 170))
