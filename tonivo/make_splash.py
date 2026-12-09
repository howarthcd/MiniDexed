#!/usr/bin/env python3
"""Makes the boot splash for the panel: tonivo/make_splash.py PHOTO [out.raw] [--title MiniDexed] [--preview out.png]

The photo is scaled to the panel's width on a black 480 x 320 picture with the title under it. The output is what
MiniDexed reads from the card as SPLASH.RAW (RGB565, high byte first, 307200 bytes). Send it with
`./tonivo/deploy.sh file splash.raw`; the name on the card is SPLASH.RAW in any case. Without the file there is no splash.
Needs Pillow (pip install pillow). The picture itself is not part of this repository.
"""
import argparse, sys
from PIL import Image, ImageChops, ImageDraw, ImageFont

W, H = 480, 320

def font(size):
    for name in ("segoeuib.ttf", "arialbd.ttf", "DejaVuSans-Bold.ttf", "Arial Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("photo")
    ap.add_argument("out", nargs="?", default="splash.raw")
    ap.add_argument("--title", default="MiniDexed")
    ap.add_argument("--preview", help="also save the picture as a PNG")
    a = ap.parse_args()

    photo = Image.open(a.photo).convert("RGB")
    bg = Image.new("RGB", photo.size, (255, 255, 255))
    box = ImageChops.difference(photo, bg).convert("L").point(lambda v: 255 if v > 40 else 0).getbbox()
    if box:                                         # cut off a white background
        photo = photo.crop(box)
    ph = round(photo.height * W / photo.width)
    photo = photo.resize((W, ph), Image.LANCZOS)
    img = Image.new("RGB", (W, H), (0, 0, 0))
    top = 36
    img.paste(photo, (0, top))
    d = ImageDraw.Draw(img)
    f = font(44)
    tw = d.textlength(a.title, font=f)
    d.text(((W - tw) / 2, top + ph + 22), a.title, font=f, fill=(235, 235, 235))

    raw = bytearray()
    rgb = img.tobytes()
    for i in range(0, len(rgb), 3):
        v = ((rgb[i] & 0xF8) << 8) | ((rgb[i + 1] & 0xFC) << 3) | (rgb[i + 2] >> 3)
        raw += bytes((v >> 8, v & 255))
    open(a.out, "wb").write(raw)
    if a.preview:
        img.save(a.preview)
    print("wrote", a.out, len(raw), "bytes")

if __name__ == "__main__":
    sys.exit(main())
