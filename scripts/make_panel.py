"""Draws res/Vagary.svg and res/EL13.svg. Rack shows no text in an SVG, so every letter becomes a shape.

    python scripts/make_panel.py [font.ttf]

The letters are Nunito Bold (SIL Open Font License), which comes with Rack.
Where the knobs and sockets go is in src/*Module.cpp too: change both.
"""
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FONT = sys.argv[1] if len(sys.argv) > 1 else "C:/Program Files/VCV/Rack2Free/res/fonts/Nunito-Bold.ttf"
WIDTH, HEIGHT = 60.96, 128.5  # 12 HP
COLUMNS = (9.48, 23.48, 37.48, 51.48)

# The colours of Junk Synth
PLATE, EDGE, BRASS, TEXT, WELL, CURVE = "#2b2a28", "#5c574e", "#bf984e", "#ece5d5", "#070b0b", "#3aa7b5"


class Font:
    def __init__(self, path):
        self.d = d = Path(path).read_bytes()
        self.t = {d[12 + 16 * i:16 + 16 * i].decode(): struct.unpack(">I", d[20 + 16 * i:24 + 16 * i])[0]
                  for i in range(self.u16(4))}
        self.em = self.u16(self.t["head"] + 18)
        self.long = self.u16(self.t["head"] + 50)
        self.metrics = self.u16(self.t["hhea"] + 34)
        cmap = self.t["cmap"]
        for i in range(self.u16(cmap + 2)):
            at = cmap + struct.unpack(">I", d[cmap + 8 + 8 * i:cmap + 12 + 8 * i])[0]
            if self.u16(at) == 4:
                self.map = at

    def u16(self, at):
        return struct.unpack(">H", self.d[at:at + 2])[0]

    def i16(self, at):
        return struct.unpack(">h", self.d[at:at + 2])[0]

    def glyph(self, char):
        m, code = self.map, ord(char)
        n = self.u16(m + 6)
        for i in range(0, n, 2):
            if code <= self.u16(m + 14 + i):
                start, delta = self.u16(m + 16 + n + i), self.u16(m + 16 + 2 * n + i)
                at = m + 16 + 3 * n + i
                if code < start:
                    return 0
                offset = self.u16(at)
                if offset == 0:
                    return (code + delta) & 0xFFFF
                g = self.u16(at + offset + 2 * (code - start))
                return (g + delta) & 0xFFFF if g else 0
        return 0

    def advance(self, g):
        return self.u16(self.t["hmtx"] + 4 * min(g, self.metrics - 1))

    def outlines(self, g):
        loca = self.t["loca"]
        if self.long:
            a, b = struct.unpack(">II", self.d[loca + 4 * g:loca + 4 * g + 8])
        else:
            a, b = 2 * self.u16(loca + 2 * g), 2 * self.u16(loca + 2 * g + 2)
        if a == b:
            return []
        p = self.t["glyf"] + a
        count = self.i16(p)
        p += 10
        if count < 0:  # made of other letters
            out = []
            while True:
                flags, part = self.u16(p), self.u16(p + 2)
                p += 4
                if flags & 1:
                    dx, dy = self.i16(p), self.i16(p + 2)
                    p += 4
                else:
                    dx, dy = struct.unpack(">bb", self.d[p:p + 2])
                    p += 2
                if flags & 0xC8:
                    raise ValueError("a letter with a scaled part")
                out += [[(x + dx, y + dy, on) for x, y, on in c] for c in self.outlines(part)]
                if not flags & 0x20:
                    return out
        ends = [self.u16(p + 2 * i) for i in range(count)]
        p += 2 * count
        p += 2 + self.u16(p)
        total, flags = ends[-1] + 1, []
        while len(flags) < total:
            f = self.d[p]
            p += 1
            flags.append(f)
            if f & 8:
                flags += [f] * self.d[p]
                p += 1

        def along(short, same):
            nonlocal p
            value, out = 0, []
            for f in flags:
                if f & short:
                    value += self.d[p] if f & same else -self.d[p]
                    p += 1
                elif not f & same:
                    value += self.i16(p)
                    p += 2
                out.append(value)
            return out

        xs = along(2, 16)
        ys = along(4, 32)
        points = [(x, y, f & 1) for x, y, f in zip(xs, ys, flags)]
        return [points[a:b + 1] for a, b in zip([0] + [e + 1 for e in ends], ends)]


font = Font(FONT)


def text(words, x, y, size, colour, spacing=0.0):
    """`words` with their middle at x, standing on y; `size` is the height of the font in mm."""
    s = size / font.em
    width = sum(font.advance(font.glyph(c)) * s + spacing for c in words) - spacing
    at, path = x - width / 2, []
    for c in words:
        g = font.glyph(c)
        for points in font.outlines(g):
            full = []  # with the points between two control points, which the font leaves out
            for i, a in enumerate(points):
                b = points[(i + 1) % len(points)]
                full.append(a)
                if not a[2] and not b[2]:
                    full.append(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 1))
            first = next(i for i, q in enumerate(full) if q[2])
            full = full[first:] + full[:first + 1]
            place = [(f"{at + q[0] * s:.3f} {y - q[1] * s:.3f}", q[2]) for q in full]
            path.append("M" + place[0][0])
            i = 1
            while i < len(place):
                if place[i][1]:
                    path.append("L" + place[i][0])
                    i += 1
                else:
                    path.append("Q" + place[i][0] + " " + place[i + 1][0])
                    i += 2
            path.append("Z")
        at += font.advance(g) * s + spacing
    return f'<path fill="{colour}" d="{"".join(path)}"/>'


def rect(x, y, w, h, fill, edge=None, round_=1.2):
    line = f' stroke="{edge}" stroke-width="0.25"' if edge else ""
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{round_}" fill="{fill}"{line}/>'


def line(x1, y1, x2, y2, colour, width):
    return f'<path d="M{x1} {y1}L{x2} {y2}" stroke="{colour}" stroke-width="{width}" fill="none"/>'


def stray(x1, x2, y, size, shift):
    """A line that strays and never repeats."""
    points = []
    for i in range(81):
        t = i / 80
        a = 2 * math.pi * t
        fade = math.sin(math.pi * t) ** 0.6
        points.append(f"{x1 + (x2 - x1) * t:.3f} {y + size * fade * (0.55 * math.sin(2.3 * a + shift) + 0.45 * math.sin(5.17 * a + 2.1 * shift)):.3f}")
    return "M" + "L".join(points)


out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}mm" height="{HEIGHT}mm" viewBox="0 0 {WIDTH} {HEIGHT}">',
       rect(0, 0, WIDTH, HEIGHT, PLATE, round_=0),
       f'<rect x="0.15" y="0.15" width="{WIDTH - 0.3}" height="{HEIGHT - 0.3}" fill="none" stroke="{EDGE}" stroke-width="0.3"/>',
       text("VAGARY", WIDTH / 2, 10.2, 7.2, TEXT, 0.9)]
out.append(f'<path d="{stray(6, WIDTH - 6, 14.0, 1.5, 0.4)}" stroke="{CURVE}" stroke-width="0.35" fill="none"/>')
out.append(f'<path d="{stray(6, WIDTH - 6, 14.0, 1.5, 1.7)}" stroke="{BRASS}" stroke-width="0.35" fill="none"/>')

NAMES = (("RATE", "DEPTH", "SMOOTH", "TOUCH"), ("BLOOM", "WIDTH", "MIX", "LEVEL"))
for names, top in zip(NAMES, (20.0, 59.5)):
    for name, x in zip(names, COLUMNS):
        out.append(line(x, top + 13, x, top + 25, EDGE, 0.3))
        out.append(text(name, x, top + 1.4, 2.9, TEXT, 0.05))
out.append(line(4, 56.0, WIDTH - 4, 56.0, EDGE, 0.2))

out.append(rect(3.0, 98.0, 27.0, 18.0, PLATE, EDGE))
out.append(rect(31.0, 98.0, 27.0, 18.0, WELL, BRASS))
for name, x in zip(("IN L", "IN R", "OUT L", "OUT R"), COLUMNS):
    out.append(text(name, x, 103.0, 2.9, TEXT, 0.05))


def logo():
    """The logo exactly as it was drawn, only smaller: 1320 by 430 in its own file."""
    drawn = (ROOT / "art" / "symbiant-horizontal-primary.svg").read_text(encoding="utf-8")
    drawn = drawn[drawn.index("</title>") + len("</title>"):drawn.rindex("</svg>")]
    size = 37.0 / 1320
    return f'<g transform="translate({WIDTH / 2 - 18.5:.3f} {122.3 - 215 * size:.3f}) scale({size:.6f})">{drawn}</g>'


def save(name, parts):
    target = ROOT / "res" / name
    target.write_text("\n".join(parts + ["</svg>"]) + "\n", encoding="utf-8", newline="\n")
    print(target, target.stat().st_size, "bytes")


save("Vagary.svg", out + [logo()])

# EL13 wears the colours of the Symbiant project: obsidian, ivory, ultraviolet and signal blue.
OBSIDIAN, GLASS, IVORY, VIOLET, BLUE, DIM = "#0d0d15", "#040409", "#f4f2ed", "#8547f5", "#36d9ff", "#4a4660"
MIDDLE = WIDTH / 2


def ribbon(y, size, shift, colour, width):
    return f'<path d="{stray(3, WIDTH - 3, y, size, shift)}" stroke="{colour}" stroke-width="{width}" fill="none" stroke-linecap="round"/>'


el13 = [out[0], rect(0, 0, WIDTH, HEIGHT, OBSIDIAN, round_=0),
        f'<rect x="0.15" y="0.15" width="{WIDTH - 0.3}" height="{HEIGHT - 0.3}" fill="none" stroke="{DIM}" stroke-width="0.3"/>',
        text("EL13", MIDDLE, 12.4, 9.5, IVORY, 1.8),
        rect(4.0, 18.0, 52.96, 33.0, GLASS, VIOLET),
        # the two who play, light beside light
        ribbon(56.0, 1.5, 0.4, VIOLET, 0.5), ribbon(56.0, 1.5, 1.7, BLUE, 0.35), ribbon(56.0, 1.2, 3.1, IVORY, 0.2)]
for name, x in (("LISTEN", 13.0), ("SUGGEST", MIDDLE), ("BUILD", 47.96)):
    el13.append(text(name, x, 71.6, 2.9, IVORY, 0.05))
el13 += [text("YES", 17.0, 91.2, 3.3, IVORY, 0.1), text("NO", 43.96, 91.2, 3.3, IVORY, 0.1), text("TAKE BACK", MIDDLE, 110.2, 3.0, IVORY, 0.1)]
save("EL13.svg", el13 + [logo()])
