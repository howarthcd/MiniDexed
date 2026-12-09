#!/usr/bin/env python3
"""Builds and runs test/ui_preview.cpp, then turns its pictures into PNGs: one per screen and size, and one sheet per
screen with the four sizes side by side (480x320, 320x480, 320x240, 240x320). Needs g++ and Pillow.

    python test/ui_preview.py [output folder]          (default build/uipreview)
"""
import glob, os, subprocess, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "uipreview"))
os.makedirs(out, exist_ok=True)
exe = os.path.join(out, "ui_preview.exe")
subprocess.check_call(["g++", "-O2", "-Wall", "-I" + os.path.join(ROOT, "src"), os.path.join(ROOT, "test", "ui_preview.cpp"),
                       os.path.join(ROOT, "src", "uirender.cpp"), os.path.join(ROOT, "src", "uifonts.cpp"), "-o", exe])
subprocess.check_call([exe, out])

screens = {}
for p in sorted(glob.glob(os.path.join(out, "*.ppm"))):
    name = os.path.basename(p)[:-4]
    im = Image.open(p)
    im.save(os.path.join(out, name + ".png"))
    os.remove(p)
    size, rest = name.split("_", 1)
    screens.setdefault(rest, []).append(im)
for rest, ims in screens.items():
    W = sum(i.width for i in ims) + 16 * (len(ims) + 1)
    H = max(i.height for i in ims) + 32
    sheet = Image.new("RGB", (W, H), (200, 200, 200))
    x = 16
    for i in ims:
        sheet.paste(i, (x, 16))
        x += i.width + 16
    sheet.save(os.path.join(out, "sheet_" + rest + ".png"))
print("pictures in", out)
