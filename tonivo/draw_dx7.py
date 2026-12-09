#!/usr/bin/env python3
"""Draws a DX7 as an illustration (no photo): tonivo/draw_dx7.py [out.png]

A front view on a white background, about 3:1, ready for tonivo/make_splash.py (which crops the white).
Everything is drawn in code at 4 x and scaled down. Needs Pillow.
"""
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 4                       # drawn at 4 x, then scaled down
W, H = 1536, 512            # design units (the case spans x 18..1506, y 14..498)

TEAL, SALMON, VIOLET, ORANGE = (52, 196, 214), (236, 120, 112), (118, 128, 214), (238, 158, 92)


def P(v):
    return int(round(v * S))


_fonts = {}


def font(size, bold=False):
    key = (size, bold)
    if key not in _fonts:
        names = ("arialbd.ttf", "DejaVuSans-Bold.ttf") if bold else ("arial.ttf", "DejaVuSans.ttf")
        _fonts[key] = None
        for name in names:
            try:
                _fonts[key] = ImageFont.truetype(name, P(size))
                break
            except OSError:
                pass
        if _fonts[key] is None:
            _fonts[key] = ImageFont.load_default()
    return _fonts[key]


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def ramp(stops, n):
    """n colours along the stops [(t, colour), ...] with t from 0 to 1."""
    out = []
    for i in range(n):
        t = i / max(1, n - 1)
        for k in range(len(stops) - 1):
            t0, c0 = stops[k]
            t1, c1 = stops[k + 1]
            if t <= t1 or k == len(stops) - 2:
                out.append(mix(c0, c1, 0 if t1 == t0 else min(1, max(0, (t - t0) / (t1 - t0)))))
                break
    return out


class Painter:
    def __init__(self):
        self.img = Image.new("RGB", (P(W), P(H)), (255, 255, 255))
        self.d = ImageDraw.Draw(self.img)

    def box(self, x0, y0, x1, y1):
        return (P(x0), P(y0), P(x1) - 1, P(y1) - 1)

    def rect(self, x0, y0, x1, y1, fill=None, r=0, outline=None, width=1.0):
        b = self.box(x0, y0, x1, y1)
        w = max(1, P(width)) if outline else 0
        if r:
            self.d.rounded_rectangle(b, P(r), fill=fill, outline=outline, width=w)
        else:
            self.d.rectangle(b, fill=fill, outline=outline, width=w)

    def grad(self, x0, y0, x1, y1, stops, r=0, horizontal=False, mask=None):
        """Fills a (rounded) box with a gradient; or fills the given mask (full size) with it."""
        bx = self.box(x0, y0, x1, y1)
        w, h = bx[2] - bx[0] + 1, bx[3] - bx[1] + 1
        if w <= 0 or h <= 0:
            return
        if horizontal:
            strip = Image.new("RGB", (w, 1))
            strip.putdata(ramp(stops, w))
        else:
            strip = Image.new("RGB", (1, h))
            strip.putdata(ramp(stops, h))
        g = strip.resize((w, h), Image.NEAREST)
        if mask is None:
            m = Image.new("L", (w, h), 0)
            ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), P(r), fill=255) if r else m.paste(255, (0, 0, w, h))
        else:
            m = mask.crop((bx[0], bx[1], bx[0] + w, bx[1] + h))
        self.img.paste(g, (bx[0], bx[1]), m)

    def line(self, pts, fill, width=1.0):
        self.d.line([(P(x), P(y)) for x, y in pts], fill=fill, width=max(1, P(width)), joint="curve")

    def text(self, x, y, s, size, fill, bold=False, anchor="la"):
        self.d.text((P(x), P(y)), s, font=font(size, bold), fill=fill, anchor=anchor)

    def shade(self, shapes, alpha, blur, colour=(0, 0, 0)):
        """Soft shadow: shapes is a list of boxes (design units) darkened by alpha (0..255) and blurred."""
        m = Image.new("L", self.img.size, 0)
        md = ImageDraw.Draw(m)
        for s in shapes:
            md.rounded_rectangle(self.box(*s[:4]), P(s[4]) if len(s) > 4 else 0, fill=alpha)
        if blur:
            m = m.filter(ImageFilter.GaussianBlur(P(blur)))
        self.img.paste(Image.new("RGB", self.img.size, colour), (0, 0), m)

    def screw(self, x, y, r=4.2):
        self.grad(x - r, y - r, x + r, y + r, [(0, (150, 146, 142)), (0.5, (90, 86, 82)), (1, (40, 37, 35))], r=r)
        self.line([(x - r * 0.65, y - r * 0.2), (x + r * 0.65, y + r * 0.2)], (30, 28, 26), 0.9)
        self.line([(x - r * 0.2, y + r * 0.65), (x + r * 0.2, y - r * 0.65)], (30, 28, 26), 0.9)


# --- the 32 algorithms: a carrier is a tuple of its modulators; ("S", k) is k carriers fed by one modulator
def ch(n):
    return () if n == 1 else (ch(n - 1),)


SH2, SH3 = ("S", 2), ("S", 3)
ALGORITHMS = [
    [ch(2), ch(4)], [ch(2), ch(4)], [ch(3), ch(3)], [ch(3), ch(3)],
    [ch(2), ch(2), ch(2)], [ch(2), ch(2), ch(2)], [ch(2), ((), ch(2))], [ch(2), ((), ch(2))],
    [ch(2), ((), ch(2))], [ch(3), ((), ())], [ch(3), ((), ())], [ch(2), ((), (), ())],
    [ch(2), ((), (), ())], [ch(2), (((), ()),)], [ch(2), (((), ()),)], [((), ch(2), ch(2))],
    [((), ch(2), ch(2))], [((), (), ch(3))], [ch(3), SH2], [SH2, ((), ())],
    [SH2, SH2], [ch(2), SH3], [(), ch(2), SH2], [(), (), SH3],
    [(), (), (), SH2], [(), ch(2), ((), ())], [(), ch(2), ((), ())], [ch(2), ch(3), ()],
    [(), (), ch(2), ch(2)], [(), (), ch(3), ()], [(), (), (), (), ch(2)], [(), (), (), (), (), ()],
]


def width_of(node):
    if node and node[0] == "S":
        return node[1]
    return max(1, sum(width_of(c) for c in node))


def depth_of(node):
    if node and node[0] == "S":
        return 2
    return 1 + max([depth_of(c) for c in node] or [0])


def draw_algorithm(p, n, cx, cy_bottom, cell_w):
    """One little operator chart: boxes for operators, lines for the routing, a bus under the carriers."""
    alg = ALGORITHMS[n]
    cols = sum(width_of(c) for c in alg)
    sx = min(5.6, (cell_w - 6) / cols)
    dy = 6.9
    bw, bh = min(4.6, sx * 0.82), 3.8
    fg, ln = (225, 225, 222), (170, 170, 168)
    boxes, lines, carriers = [], [], []

    def place(node, left, level):
        if node and node[0] == "S":
            xs = [left + (i + 0.5) * sx for i in range(node[1])]
            top = (sum(xs) / len(xs), level + 1)
            for x in xs:
                boxes.append((x, level))
                lines.append(((x, level), top))
            boxes.append(top)
            return xs[0], xs
        cx_, x = left, left
        kids = []
        for c in node:
            kx, _ = place(c, x, level + 1)
            kids.append(kx)
            x += width_of(c) * sx
        mid = (sum(kids) / len(kids)) if kids else left + 0.5 * sx
        for k in kids:
            lines.append(((mid, level), (k, level + 1)))
        boxes.append((mid, level))
        return mid, [mid]

    left = cx - cols * sx / 2
    for c in alg:
        _, xs = place(c, left, 0)
        carriers += xs
        left += width_of(c) * sx

    def xy(pt):
        return pt[0], cy_bottom - pt[1] * dy
    for a, b in lines:
        p.line([xy(a), xy(b)], ln, 0.7)
    bus = cy_bottom + bh * 0.5 + 1.6
    for x in carriers:
        p.line([(x, cy_bottom), (x, bus)], ln, 0.7)
    p.line([(min(carriers), bus), (max(carriers), bus)], ln, 0.7)
    top = max(boxes, key=lambda b: (b[1], -b[0]))      # feedback loop on the highest operator
    tx, ty = xy(top)
    p.line([(tx + bw / 2, ty), (tx + bw / 2 + 1.6, ty), (tx + bw / 2 + 1.6, ty - bh / 2 - 1.6),
            (tx, ty - bh / 2 - 1.6), (tx, ty - bh / 2)], ln, 0.6)
    for b in boxes:
        x, y = xy(b)
        p.rect(x - bw / 2, y - bh / 2, x + bw / 2, y + bh / 2, fg)
    p.text(cx, bus + 1.2, str(n + 1), 4.2, (150, 150, 150), anchor="ma")


def draw_dx7_letters(p, x, y, h):
    """The model name as wide geometric letters with a brushed-metal gradient (not the real logotype)."""
    m = Image.new("L", p.img.size, 0)
    md = ImageDraw.Draw(m)
    t = h * 0.24                                   # stroke
    slant = h * 0.10

    def poly(pts):
        md.polygon([(P(x + px + slant * (1 - py / h)), P(y + py)) for px, py in pts], fill=255)

    def cut(pts):
        md.polygon([(P(x + px + slant * (1 - py / h)), P(y + py)) for px, py in pts], fill=0)
    # D
    dw = h * 1.45
    poly([(0, 0), (dw - h * 0.38, 0), (dw, h * 0.38), (dw, h - h * 0.38), (dw - h * 0.38, h), (0, h)])
    cut([(t, t), (dw - h * 0.38 - t * 0.4, t), (dw - t, h * 0.38 + t * 0.3), (dw - t, h - h * 0.38 - t * 0.3),
         (dw - h * 0.38 - t * 0.4, h - t), (t, h - t)])
    # X
    x0 = dw + h * 0.16
    xw = h * 1.45
    poly([(x0, 0), (x0 + t * 1.25, 0), (x0 + xw, h), (x0 + xw - t * 1.25, h)])
    poly([(x0 + xw - t * 1.25, 0), (x0 + xw, 0), (x0 + t * 1.25, h), (x0, h)])
    # 7
    x1 = x0 + xw + h * 0.16
    sw = h * 1.05
    poly([(x1, 0), (x1 + sw, 0), (x1 + sw, t), (x1 + t * 1.4, h), (x1, h), (x1 + sw - t * 1.6, t), (x1, t)])
    total = x1 + sw + slant
    # a shadow under the letters, then the metal
    sh = m.filter(ImageFilter.GaussianBlur(P(1.2)))
    p.img.paste(Image.new("RGB", p.img.size, (0, 0, 0)), (P(1.2), P(1.6)), sh)
    p.grad(x, y, x + total + 2, y + h + 1,
           [(0, (250, 250, 252)), (0.42, (200, 202, 208)), (0.5, (128, 130, 138)), (0.62, (178, 180, 186)),
            (1, (238, 238, 242))], mask=m)
    return total


def draw_keyboard(p, x0, x1, y0, y1):
    nw = 36
    kw = (x1 - x0) / nw
    bl = y0 + (y1 - y0) * 0.63                     # black keys end here
    p.rect(x0 - 1, y0 - 2, x1 + 1, y1, (22, 20, 20))
    for i in range(nw):
        a, b = x0 + i * kw + 0.6, x0 + (i + 1) * kw - 0.6
        p.grad(a, y0, b, y1 - 0.5, [(0, (214, 212, 206)), (0.04, (238, 237, 232)), (0.5, (252, 252, 250)),
                                    (0.93, (246, 246, 243)), (0.94, (224, 223, 218)), (1, (196, 195, 190))], r=1.2)
        p.rect(a, y0, a + 1.0, y1 - 1, (255, 255, 255))         # left edge highlight
    # shade of the panel lip on the top of the keys
    p.shade([(x0, y0 - 6, x1, y0 + 2)], 120, 4)
    blacks = []
    for i in range(nw - 1):
        if i % 7 in (0, 1, 3, 4, 5):               # a black key after C, D, F, G, A
            off = {0: -0.10, 1: 0.10, 3: -0.12, 4: 0.0, 5: 0.12}[i % 7]
            c = x0 + (i + 1 + off) * kw
            blacks.append((c - kw * 0.29, c + kw * 0.29))
    p.shade([(a + 1.5, y0, b + 4, bl + 6, 2) for a, b in blacks], 110, 2.5)
    for a, b in blacks:
        p.grad(a, y0 - 1, b, bl, [(0, (8, 8, 9)), (1, (18, 18, 20))], r=1.5)
        # the top face, lit from the front, and the sloped front end
        p.grad(a + 2.2, y0, b - 2.2, bl - 9, [(0, (20, 20, 22)), (0.75, (46, 46, 50)), (1, (62, 62, 68))], r=1)
        p.grad(a + 1.2, bl - 8, b - 1.2, bl - 1, [(0, (96, 96, 102)), (1, (34, 34, 38))], r=1)
        p.line([(a + 3, y0 + 4), (a + 3, bl - 12)], (78, 78, 84), 0.8)


def draw_wheel(p, x0, y0, x1, y1, centre_mark):
    p.rect(x0 - 6, y0 - 7, x1 + 6, y1 + 7, (86, 76, 70), 6)
    p.rect(x0 - 5, y0 - 6, x1 + 5, y1 + 6, (6, 5, 5), 5)
    p.rect(x0 - 5, y1 + 5, x1 + 5, y1 + 6.5, (70, 62, 58))           # lit lower edge of the slot
    p.grad(x0, y0, x1, y1, [(0, (12, 12, 12)), (0.22, (78, 76, 74)), (0.5, (150, 148, 145)), (0.78, (78, 76, 74)),
                            (1, (12, 12, 12))], r=3)
    y = y0 + 3
    while y < y1 - 2:                                                   # ridges
        p.line([(x0 + 1.5, y), (x1 - 1.5, y)], (30, 29, 28), 1.0)
        y += 4.2
    p.rect(x0, y0, x0 + 2, y1, (30, 29, 29))
    p.rect(x1 - 2, y0, x1, y1, (30, 29, 29))
    if centre_mark:
        cy = (y0 + y1) / 2
        p.rect(x0 + 2, cy - 1.2, x1 - 2, cy + 1.2, (230, 230, 226))


def button(p, x0, y0, x1, y1, c):
    p.rect(x0 - 0.8, y0 - 0.8, x1 + 0.8, y1 + 1.2, (20, 17, 16), 1.6)
    p.grad(x0, y0, x1, y1, [(0, mix(c, (255, 255, 255), 0.45)), (0.25, c), (1, mix(c, (0, 0, 0), 0.28))], r=1.2)


def label(p, x, y, s, size=5.0, fill=(196, 192, 186), anchor="la"):
    p.text(x, y, s, size, fill, anchor=anchor)


def main():
    p = Painter()
    X0, X1, Y0, Y1 = 18, 1506, 14, 498

    # --- the case: dark brown, lighter top bevel, rounded end cheeks
    p.rect(X0, Y0, X1, Y1, (34, 27, 24), 9)
    p.grad(X0, Y0, X1, Y0 + 14, [(0, (128, 110, 98)), (0.35, (88, 74, 66)), (1, (36, 29, 26))], r=8)
    cheek = [(0, (30, 24, 21)), (0.15, (96, 80, 70)), (0.4, (66, 54, 48)), (1, (28, 22, 20))]
    p.grad(X0, Y0 + 3, X0 + 27, Y1, cheek, r=8, horizontal=True)
    p.grad(X1 - 27, Y0 + 3, X1, Y1, cheek[::-1], r=8, horizontal=True)
    p.grad(X0 + 1, Y0 + 1, X1 - 1, Y0 + 5, [(0, (170, 150, 136)), (1, (110, 94, 84))], r=3)   # top highlight
    p.rect(X0 + 4, Y1 - 4, X1 - 4, Y1 - 1, (58, 48, 43), 1.5)                               # front lip

    PX0, PX1 = 44, 1480
    # --- upper panel: near black, the jack labels along the top
    p.grad(PX0, 24, PX1, 141, [(0, (36, 31, 29)), (0.08, (22, 19, 18)), (1, (14, 12, 11))], r=2)
    p.line([(PX0 + 2, 25), (PX1 - 2, 25)], (70, 60, 55), 0.8)
    for x, s in ((86, "OUTPUT"), (114, "VOLUME"), (142, "MODULATION"), (175, "SUSTAIN"), (202, "PORTAMENTO"),
                 (268, "IN"), (310, "OUT"), (352, "THRU")):
        label(p, x, 30, s, 4.2, (150, 146, 140))
    w = draw_dx7_letters(p, 186, 88, 33)
    label(p, 186 + w + 10, 116, "DIGITAL PROGRAMMABLE ALGORITHM SYNTHESIZER", 5.4, (170, 166, 160))

    # the algorithm charts, two rows of 16
    ax0, ax1 = 728, 1228
    label(p, ax0 + 2, 46, "ALGORITHM", 4.6, (170, 166, 160))
    cw = (ax1 - ax0) / 16
    for n in range(32):
        row, col = divmod(n, 16)
        draw_algorithm(p, n, ax0 + (col + 0.5) * cw, 82 + row * 38, cw)
    for k in (4, 8, 12):
        p.line([(ax0 + k * cw, 52), (ax0 + k * cw, 132)], (80, 76, 72), 0.6)
    p.line([(ax0, 52), (ax1, 52)], (80, 76, 72), 0.6)

    # EG graph and keyboard level scaling chart
    label(p, 1236, 46, "EG / PITCH EG", 4.6, (170, 166, 160))
    p.rect(1236, 54, 1334, 120, (16, 14, 13), 0, (150, 146, 140), 0.8)
    for k in range(1, 6):
        p.line([(1236 + k * 98 / 6, 55), (1236 + k * 98 / 6, 119)], (62, 58, 55), 0.5)
    for k in range(1, 4):
        p.line([(1237, 54 + k * 66 / 4), (1333, 54 + k * 66 / 4)], (62, 58, 55), 0.5)
    p.line([(1240, 116), (1258, 60), (1272, 86), (1300, 94), (1312, 94), (1328, 116)], (236, 236, 232), 1.3)
    label(p, 1392, 46, "KEYBOARD LEVEL SCALING", 4.6, (170, 166, 160), anchor="ma")
    kx0, ky0, kx1, ky1 = 1350, 54, 1434, 128
    p.rect(kx0, ky0, kx1, ky1, (16, 14, 13), 0, (150, 146, 140), 0.8)
    mx, my = (kx0 + kx1) / 2, (ky0 + ky1) / 2
    lc = (214, 214, 210)
    p.line([(kx0 + 2, ky0 + 2), (mx, my), (kx1 - 2, ky0 + 2)], lc, 0.9)
    p.line([(kx0 + 2, ky1 - 2), (mx, my), (kx1 - 2, ky1 - 2)], lc, 0.9)
    p.line([(kx0 + 2, my - 14), (kx0 + 20, my - 9), (mx, my)], lc, 0.7)
    p.line([(mx, my), (kx1 - 20, my + 9), (kx1 - 2, my + 14)], lc, 0.7)
    p.line([(mx, ky0 + 1), (mx, ky1 - 1)], (100, 96, 92), 0.6)
    label(p, mx, ky1 + 2, "BREAK POINT", 4.2, (150, 146, 140), anchor="ma")
    for x, y in ((52, 44), (1472, 44)):
        p.screw(x, y)

    # --- control panel: warm grey-brown, a lit top edge and a shadow line under it
    p.rect(PX0, 141, PX1, 148, (12, 10, 9))
    p.grad(PX0, 147, PX1, 252, [(0, (112, 98, 90)), (0.03, (82, 71, 65)), (0.5, (70, 60, 55)),
                                (1, (56, 48, 44))], r=1.5)
    p.line([(PX0 + 1, 251.5), (PX1 - 1, 251.5)], (34, 29, 27), 1.0)
    for x, y in ((52, 236), (1472, 236)):
        p.screw(x, y)

    # volume and data entry sliders
    label(p, 140, 156, "VOLUME", 4.6)
    label(p, 216, 156, "DATA ENTRY", 4.6)
    p.line([(216, 163), (318, 163)], (150, 144, 136), 0.6)
    for sx, knob in ((157, 210), (230, 192)):
        p.rect(sx - 4.5, 168, sx + 4.5, 236, (10, 9, 8), 2)
        p.line([(sx - 4.5, 236.5), (sx + 4.5, 236.5)], (120, 108, 100), 0.6)
        for k in range(12):
            ty = 172 + k * 5.4
            p.line([(sx + 9, ty), (sx + 9 + (5 if k % 4 == 0 else 3), ty)], (176, 170, 162), 0.6)
        p.shade([(sx - 12, knob - 6, sx + 14, knob + 9, 2)], 150, 2)
        p.grad(sx - 12, knob - 8, sx + 12, knob + 7, [(0, (110, 108, 106)), (0.15, (56, 54, 52)),
                                                      (0.5, (30, 29, 28)), (1, (16, 15, 15))], r=2)
        p.rect(sx - 12, knob - 1, sx + 12, knob + 0.6, (214, 212, 206))
    label(p, 266, 205, "NO", 4.2)
    label(p, 297, 205, "YES", 4.2)
    button(p, 262, 212, 289, 225, TEAL)
    button(p, 293, 212, 320, 225, TEAL)
    label(p, 266, 229, "OFF", 4.2)
    label(p, 297, 229, "ON", 4.2)

    # the coloured button groups
    label(p, 376, 156, "STORE", 4.2)
    label(p, 410, 152, "MEMORY PROTECT", 4.2)
    p.line([(408, 158), (466, 158)], (150, 144, 136), 0.6)
    label(p, 410, 160, "INTERNAL", 3.8)
    label(p, 440, 160, "CARTRIDGE", 3.8)
    label(p, 472, 156, "OPERATOR", 4.2)
    for x0, c in ((375, SALMON), (408, TEAL), (438, TEAL), (470, VIOLET)):
        button(p, x0, 166, x0 + 27, 179, c)
    label(p, 376, 204, "EDIT", 4.2)
    label(p, 410, 200, "MEMORY SELECT", 4.2)
    p.line([(408, 206), (466, 206)], (150, 144, 136), 0.6)
    label(p, 472, 204, "FUNCTION", 4.2)
    for x0, c in ((375, VIOLET), (408, TEAL), (438, TEAL), (470, ORANGE)):
        button(p, x0, 212, x0 + 27, 225, c)
    p.rect(408, 229, 465, 231.5, (226, 224, 218))

    # the red two digit display beside the LCD
    p.rect(530, 185, 694, 224, (8, 7, 7), 2.5)
    p.line([(530, 224.5), (694, 224.5)], (118, 106, 98), 0.7)
    p.grad(535, 190, 590, 219, [(0, (40, 8, 8)), (1, (22, 4, 4))], r=1)
    seg_on = {"3": "abcdg", "2": "abged"}
    for i, ch_ in enumerate("32"):
        sx0, sy0, sw, shh, t = 545 + i * 21, 194, 13, 21, 2.6
        segs = {"a": (sx0 + 1, sy0, sx0 + sw - 1, sy0 + t), "g": (sx0 + 1, sy0 + shh / 2 - t / 2, sx0 + sw - 1, sy0 + shh / 2 + t / 2),
                "d": (sx0 + 1, sy0 + shh - t, sx0 + sw - 1, sy0 + shh), "f": (sx0, sy0 + 1, sx0 + t, sy0 + shh / 2),
                "b": (sx0 + sw - t, sy0 + 1, sx0 + sw, sy0 + shh / 2), "e": (sx0, sy0 + shh / 2, sx0 + t, sy0 + shh - 1),
                "c": (sx0 + sw - t, sy0 + shh / 2, sx0 + sw, sy0 + shh - 1)}
        for k, b in segs.items():
            p.rect(*b, fill=(255, 64, 48) if k in seg_on[ch_] else (58, 14, 12), r=0.8)
    p.shade([(548, 196, 588, 214, 2)], 40, 3, (255, 60, 40))           # a faint glow
    p.grad(597, 190, 689, 219, [(0, (128, 134, 124)), (0.12, (170, 176, 164)), (1, (150, 156, 144))], r=1)
    p.text(601, 194, "INTERNAL VOICE", 7.4, (40, 46, 40))
    p.text(601, 206, "INT32 E.PIANO 1", 7.4, (40, 46, 40))

    # two rows of 16 function buttons with their labels
    fx0, fpitch, fw = 733, 31.1, 26.5
    top_labels = ["OPERATOR", "", "", "", "", "", "ALGORITHM", "FEEDBACK", "WAVE", "SPEED", "DELAY", "PMD",
                  "AMD", "SYNC", "PITCH", "AMPLITUDE"]
    bot_labels = ["RATE", "LEVEL", "MODE", "COARSE", "FINE", "DETUNE", "RATE", "LEVEL", "BREAK", "CURVE",
                  "DEPTH", "RATE", "LEVEL", "RANGE", "TRANSPOSE", "NAME"]
    label(p, fx0, 151, "OPERATOR ON/OFF   EG COPY", 4.0)
    p.line([(fx0, 157), (fx0 + 5 * fpitch + fw, 157)], (150, 144, 136), 0.6)
    p.line([(fx0 + 6 * fpitch, 157), (fx0 + 15 * fpitch + fw, 157)], (150, 144, 136), 0.6)
    for row, y in enumerate((166, 212)):
        for col in range(16):
            x = fx0 + col * fpitch
            button(p, x, y, x + fw, y + 13, TEAL)
            p.text(x + 2.5, y + 2.6, str(row * 16 + col + 1), 5.6, (14, 70, 78), bold=True)
            if row == 0 and top_labels[col]:
                label(p, x, 160, top_labels[col], 3.8)
            if row == 1:
                label(p, x, 205, bot_labels[col], 3.8)
            label(p, x, y + 16, ("MASTER" if col == 0 else "MODE" if col % 3 == 0 else "") if row == 0 else
                  ("RANGE" if col % 2 == 0 else "ASSIGN" if col % 5 == 0 else ""), 3.8)
    p.line([(fx0, 200), (fx0 + 15 * fpitch + fw, 200)], (150, 144, 136), 0.6)

    # the cartridge slot
    p.rect(1306, 166, 1394, 190, (26, 22, 20), 2)
    p.grad(1310, 170, 1390, 186, [(0, (2, 2, 2)), (1, (20, 18, 17))], r=1)
    p.line([(1306, 190.5), (1394, 190.5)], (130, 116, 106), 0.7)
    label(p, 1350, 194, "CARTRIDGE", 4.2, anchor="ma")

    # --- the black strip between the panel and the keys
    p.grad(PX0, 252, PX1, 288, [(0, (26, 22, 20)), (0.12, (44, 38, 35)), (0.25, (20, 17, 16)), (1, (10, 9, 9))])

    # pitch and modulation wheels
    p.grad(PX0, 288, 212, 494, [(0, (16, 14, 13)), (0.2, (30, 26, 24)), (1, (24, 21, 19))])
    p.line([(211.5, 288), (211.5, 494)], (8, 7, 7), 1.2)
    label(p, 104, 318, "PITCH", 4.6, anchor="ma")
    label(p, 162, 318, "MODULATION", 4.6, anchor="ma")
    draw_wheel(p, 93, 334, 115, 438, True)
    draw_wheel(p, 151, 334, 173, 438, False)
    label(p, 120, 334, "UP", 3.8)
    label(p, 120, 438, "DOWN", 3.8)
    label(p, 178, 334, "MAX", 3.8)
    label(p, 178, 438, "MIN", 3.8)

    # the 61 keys, C to C, and the cheek to the right of them
    draw_keyboard(p, 213, 1431, 289, 493)
    p.grad(1431, 288, PX1, 494, [(0, (16, 14, 13)), (0.2, (30, 26, 24)), (1, (24, 21, 19))])
    p.line([(1431.5, 288), (1431.5, 494)], (8, 7, 7), 1.2)
    p.shade([(PX0, 288, PX1, 291)], 90, 2)

    img = p.img.resize((W, H), Image.LANCZOS)
    img.save(sys.argv[1] if len(sys.argv) > 1 else "dx7_drawn.png")


if __name__ == "__main__":
    main()
