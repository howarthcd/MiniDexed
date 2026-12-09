#!/usr/bin/env python3
"""Draws a DX7 as an illustration (no photo): tonivo/draw_dx7.py [out.png]

White background, about 3:1, ready for tonivo/make_splash.py (which crops the white). Needs Pillow.
"""
import sys
from PIL import Image, ImageDraw, ImageFont

S = 4                       # drawn at 4 x, then scaled down
W, H = 1536, 520


def font(size):
    for name in ("segoeuib.ttf", "arialbd.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size * S)
        except OSError:
            pass
    return ImageFont.load_default()


def main():
    img = Image.new("RGB", (W * S, H * S), (255, 255, 255))
    d = ImageDraw.Draw(img)

    def rect(x0, y0, x1, y1, fill, r=0, outline=None, width=1):
        box = (x0 * S, y0 * S, x1 * S, y1 * S)
        if r:
            d.rounded_rectangle(box, r * S, fill=fill, outline=outline, width=width * S)
        else:
            d.rectangle(box, fill=fill, outline=outline, width=width * S)

    # case, with a lighter top edge
    rect(18, 14, 1518, 496, (58, 44, 40), 14)
    rect(22, 18, 1514, 30, (92, 76, 70), 8)
    rect(22, 30, 1514, 492, (40, 30, 28), 10)
    # upper panel
    rect(40, 28, 1480, 140, (18, 16, 16), 6)
    d.text((108 * S, 66 * S), "DX7", font=font(56), fill=(225, 225, 232))
    d.text((330 * S, 100 * S), "DIGITAL PROGRAMMABLE ALGORITHM SYNTHESIZER", font=font(9), fill=(150, 150, 156))
    # the 32 algorithm charts: little clusters of squares
    for n in range(32):
        row, col = divmod(n, 16)
        x0, y0 = 735 + col * 29, 48 + row * 42
        for k in range(6):
            kx, ky = x0 + (k % 3) * 8, y0 + (k // 3) * 11
            rect(kx, ky, kx + 6, ky + 6, (215, 215, 215))
    rect(1235, 55, 1332, 125, (24, 22, 22), 0, (170, 170, 170), 1)          # EG / pitch EG graph
    d.line([(1240 * S, 105 * S), (1262 * S, 62 * S), (1275 * S, 80 * S), (1300 * S, 112 * S), (1326 * S, 116 * S)],
           fill=(230, 230, 230), width=2 * S)
    rect(1345, 55, 1470, 125, (24, 22, 22), 0, (170, 170, 170), 1)          # keyboard level scaling
    d.line([(1407 * S, 60 * S), (1407 * S, 120 * S)], fill=(190, 190, 190), width=S)
    d.line([(1350 * S, 90 * S), (1465 * S, 90 * S)], fill=(190, 190, 190), width=S)
    d.line([(1352 * S, 114 * S), (1407 * S, 90 * S), (1462 * S, 64 * S)], fill=(235, 235, 235), width=2 * S)

    # control panel
    rect(40, 142, 1480, 278, (74, 62, 60), 4)
    for x in (156, 232):                                                    # volume and data entry sliders
        rect(x - 6, 164, x + 6, 250, (14, 12, 12), 3)
        rect(x - 17, 196, x + 17, 220, (30, 28, 28), 3, (110, 110, 110), 1)
        rect(x - 17, 206, x + 17, 210, (200, 200, 200))
    pink, blue, cyan, orange, violet = (232, 128, 128), (60, 170, 205), (46, 190, 200), (232, 160, 90), (116, 116, 214)
    for (x, y, c) in [(378, 162, pink), (438, 162, cyan), (490, 162, violet), (438, 240, cyan), (490, 240, cyan),
                      (378, 240, violet), (546, 240, orange)]:
        rect(x, y, x + 46, y + 24, c, 2)
    # displays
    rect(541, 192, 590, 232, (14, 8, 8), 3)
    d.text((548 * S, 194 * S), "32", font=font(34), fill=(235, 60, 50))
    rect(598, 192, 698, 232, (118, 124, 118), 3)
    d.text((604 * S, 194 * S), "INTERNAL VOICE", font=font(9), fill=(40, 46, 40))
    d.text((604 * S, 210 * S), "INT32:TAKE OFF", font=font(9), fill=(40, 46, 40))
    # the two rows of 16 function buttons
    for row, y in enumerate((166, 232)):
        for col in range(16):
            x = 731 + col * 38
            rect(x, y, x + 32, y + 22, cyan, 2)
            rect(x, y, x + 32, y + 5, (110, 220, 226), 2)
    rect(1306, 166, 1392, 188, (14, 12, 12), 3)                              # cartridge slot

    # pitch and modulation wheels
    rect(44, 286, 212, 492, (26, 20, 20), 6)
    for x in (92, 152):
        rect(x - 13, 312, x + 13, 462, (14, 12, 12), 8)
        rect(x - 8, 330, x + 8, 440, (58, 54, 54), 6)
    # the 61 keys, C to C
    kx0, kx1, ky0, ky1 = 216, 1466, 286, 494
    rect(kx0 - 2, ky0 - 4, kx1 + 2, ky1, (16, 14, 14))
    nw = 36
    kw = (kx1 - kx0) / nw
    for i in range(nw):
        x0 = kx0 + i * kw
        rect(x0 + 1, ky0, x0 + kw - 1, ky1 - 2, (250, 250, 247), 3, (190, 190, 185), 1)
    for i in range(nw - 1):
        if i % 7 in (0, 1, 3, 4, 5):                                          # black key after C, D, F, G, A
            x0 = kx0 + (i + 1) * kw - kw * 0.30
            rect(x0, ky0, x0 + kw * 0.60, ky0 + 128, (14, 14, 16), 2)
            rect(x0 + 3, ky0 + 4, x0 + kw * 0.60 - 3, ky0 + 40, (44, 44, 50), 2)

    img = img.resize((W, H), Image.LANCZOS)
    img.save(sys.argv[1] if len(sys.argv) > 1 else "dx7_drawn.png")


if __name__ == "__main__":
    main()
