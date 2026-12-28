#!/usr/bin/env python3
"""Draws the logo, icons and banners. Needs rsvg-convert, fontTools, Pillow and the URW Gothic font (fonts-urw-base35)."""
import io
import math
import subprocess
from dataclasses import dataclass
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONTS = "/usr/share/fonts/opentype/urw-base35/URWGothic-%s.otf"
FONT = TTFont(FONTS % "Demi")
CREAM = "#fbeed3"
GOLD = "#ffd27a"
LETTERS = [chr(c) for c in range(32, 256)]


@dataclass(frozen=True)
class Look:
    night: str = "#101c22"
    wolf: tuple = ("#3f968e", "#5fb5a7", "#8a3230", "#c56a30", "#3f7278")
    steel: str = "#386470"
    line: str = "#68bfb0"
    eye: str = CREAM
    teeth: str = CREAM


LOOK = Look()
NIGHT = LOOK.night
GREY = ("#26383f", "#2f444c", "#293b42", "#324850", "#26383f")
MOODS = {  # what the apps show while they sync
    "off": Look(wolf=GREY, steel="#1f3037", line="#2f4851", eye=NIGHT, teeth="#4a5f66"),
    "on": Look(steel="#1f3037", line="#2f4851", eye=NIGHT),
    "lit": Look(steel="#437886", line="#9df0df", eye=GOLD),
    "fail": Look(wolf=GREY, steel="#1f3037", line="#2f4851", eye="#e2574c", teeth="#4a5f66"),
}


def stroke(x0, y0, x1, y1, a, b, color):
    """A cut that thins out at both ends. a and b: how much each side bends."""
    dx, dy, mx, my = x1 - x0, y1 - y0, (x0 + x1) / 2, (y0 + y1) / 2
    return (f'<path d="M{x0},{y0} Q{mx - dy * a:.1f},{my + dx * a:.1f} {x1},{y1} '
            f'Q{mx - dy * b:.1f},{my + dx * b:.1f} {x0},{y0}Z" fill="{color}"/>')


def spiral(x, start, turn, turns, width, color, tail=""):
    points = []
    for i in range(61):
        angle, radius = start + turn * turns * math.tau * i / 60, 13 * (1 - i / 60 * .86)
        points.append(f"{x + radius * math.cos(angle):.2f},{14 + radius * math.sin(angle):.2f}")
    return (f'<path d="{tail or "M"}{" L".join(points)}" fill="none" stroke="{color}" stroke-width="{width}" '
            'stroke-linecap="round" stroke-linejoin="round"/>')


def sword(look, thick):
    """Engraved, with a hilt that ends in two spirals. x from -44 to 44, y from 0 to 200, the tip."""
    color, line = look.steel, look.line
    out = spiral(-30, 0, -1, 1.35, 8, color, "M0,62 C-14,60 -17,40 -17,16 L") + spiral(30, math.pi, 1, 1.35, 8, color, "M0,62 C14,60 17,40 17,16 L")
    out += (f'<path d="M-9,24 L0,14 L9,24 L7,56 H-7Z M-26,56 Q0,48 26,56 L38,70 L20,74 L16,84 H-16 L-20,74 L-38,70Z '
            f'M-15,80 H15 L18,148 L10,166 L0,200 L-10,166 L-18,148Z" fill="{color}"/>')
    pen = f'fill="none" stroke="{line}" stroke-width="{1.7 * thick}" stroke-linejoin="round"'
    for side in (1, -1):
        out += (f'<g transform="scale({side},1)"><path {pen} d="M3,86 V160 M8,160 V138 H13 V122 H8 V110 M8,88 V100 H12 V112 H8 V104 '
                'M6,63 H20 L27,68 M10,69 H15"/></g>')
        out += spiral(30 * side, math.pi if side > 0 else 0, side, 1.25, 1.5 * thick, line)
    return out + (f'<path {pen} d="M0,20 L5,26 L4,34 H-4 L-5,26Z M-4,39 H4 M-4,44 H4 M-4,49 H4"/>'
                  f'<circle cx="0" cy="65" r="3.2" fill="{line}"/>')


HEAD = ("M0,45 Q2,39 9,38 Q22,37 33,30 Q38,22 48,17 Q50,4 58,-9 Q63,-2 65,7 Q72,-10 86,-22 Q87,-2 83,14 Q98,14 116,6 Q110,18 101,25 "
        "Q117,28 134,24 Q124,37 110,41 Q124,48 140,48 Q128,58 111,58 Q122,69 136,74 Q121,79 106,74 Q112,87 122,97 Q105,95 94,86 "
        "Q93,97 96,108 Q80,98 74,82 Q66,74 56,74 Q38,80 22,75 L14,67 L22,66 Q36,67 48,57 Q34,59 22,55 L8,55 Q1,52 0,45Z")
CUTS = [(70, 9, 83, -13, .03, -.17), (3, 46, 9, 42.5, .15, -.4), (17, 44, 32, 41, -.18, .02), (20, 50, 36, 47, -.16, .04),
        (80, 24, 104, 16, .14, -.03), (82, 38, 116, 32, .12, 0), (82, 52, 120, 52, .1, -.03), (80, 64, 114, 70, .03, -.12),
        (78, 74, 104, 88, .02, -.14), (58, 46, 78, 32, .22, -.02), (56, 64, 74, 52, .24, .03)]


def wolf(look, simple):
    out = f'<path d="{HEAD}" fill="url(#wolf)"/>'
    out += (f'<path d="M10,54.5 L17,54.5 L12.5,65Z M27,55.5 L32,56.5 L28,61Z M20,67 L25.5,66.8 L23,59Z" fill="{look.teeth}"/>'
            f'<path d="M32,40 Q44,29 62,25 Q53,33 50,38 Q42,43 32,40Z" fill="{look.night}"/>'
            f'<path d="M37,39 L55,29.5 Q50,34 48,37 Q42,40.5 37,39Z" fill="{look.eye}"/>')
    return out + "".join(stroke(*cut, look.night) for cut in CUTS[:1 if simple else None])


def mark(x, y, size, look=LOOK, simple=False):
    """The emblem: a wolf in front of an engraved sword. size: its side; simple: for less than 60 pixels."""
    stops = "".join(f'<stop offset="{o}" stop-color="{c}"/>' for o, c in zip((0, .3, .56, .75, 1), look.wolf))
    return (f'<linearGradient id="wolf" gradientUnits="userSpaceOnUse" x1="0" x2="150" y1="0" y2="30">{stops}</linearGradient>'
            f'<g transform="translate({x},{y}) scale({size / 130})">'
            f'<g transform="translate(101,2.5) scale(.615)">{sword(look, 1.5 if simple else 1)}</g><g transform="translate(4,35) scale(.68)">'
            f'<path d="{HEAD}" fill="{look.night}" stroke="{look.night}" stroke-width="7" stroke-linejoin="round"/>{wolf(look, simple)}</g></g>')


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


def render(width, height, body):
    return subprocess.run(["rsvg-convert", "-w", str(width), "-h", str(height)], input=svg(width, height, body).encode(),
                          capture_output=True, check=True).stdout


def png(name, width, height, body):
    (ROOT / name).write_bytes(render(width, height, body))


def picture(name, size, look):
    """For the apps: width and height in two bytes each, little endian, and the pixels in RGB."""
    pixels = Image.open(io.BytesIO(render(size, size, mark(0, 0, size, look)))).convert("RGB").tobytes()
    (ROOT / name).write_bytes(size.to_bytes(2, "little") * 2 + pixels)


def font(name, weight, size):
    """For the apps: height, width of each Latin-1 letter from the space on, and their opacity, letter by letter."""
    face = ImageFont.truetype(FONTS % weight, size * 8)  # drawn large and reduced: hinting joins the dot of the i
    height, widths, pixels = math.ceil(sum(face.getmetrics()) / 8), [], b""
    for letter in LETTERS:
        widths.append(0 if "\x7f" <= letter <= "\xa0" else round(face.getlength(letter) / 8))
        if widths[-1]:
            cell = Image.new("L", (widths[-1] * 8, height * 8))
            ImageDraw.Draw(cell).text((0, 0), letter, 255, face)
            pixels += cell.resize((widths[-1], height), Image.BOX).tobytes()
    (ROOT / name).write_bytes(bytes([height, *widths]) + pixels)


for name in ("art/icon.svg", "server/dusksync/icon.svg"):  # the server also shows it on its page
    (ROOT / name).write_text(svg(130, 130, mark(0, 0, 130), radius=24))
(ROOT / "art/logo.svg").write_text(svg(400, 128, mark(10, 4, 120) + word(140, 80, 54), radius=16))
png("consoles/3ds/icon.png", 48, 48, mark(1, 1, 46, simple=True))
png("consoles/3ds/banner.png", 256, 128, mark(3, 0, 128) + word(140, 73, 23))
for console, emblem, title, body in (("3ds", 132, 20, 14), ("wii", 200, 25, 18)):
    for mood, look in MOODS.items():
        picture(f"consoles/{console}/ui/{mood}.pic", emblem, look)
    font(f"consoles/{console}/ui/title.font", "Demi", title)
    font(f"consoles/{console}/ui/body.font", "Demi", body)
png("consoles/wii/icon.png", 128, 48, mark(1, 1, 46, simple=True) + word(50, 29, 15.5))
png("consoles/wii-channel/icon.png", 112, 44, mark(0, 1, 42, simple=True) + word(43, 27, 14))
png("consoles/wii-channel/logo.png", 448, 144, mark(4, 4, 136) + word(148, 90, 58))
png("consoles/switch/res/icon.png", 256, 256, mark(4, 4, 248))
png("consoles/switch/res/banner.png", 1280, 365, mark(520, 20, 260) + word(800, 180, 90))  # buttons at the left, fades below
png("art/social.png", 1280, 640, mark(60, 60, 520) + word(610, 360, 134))
