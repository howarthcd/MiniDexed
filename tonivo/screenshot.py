#!/usr/bin/env python3
"""Saves what the Pi's display is showing as a PNG.

    python tonivo/screenshot.py [out.png] [--host 192.168.1.250] [--scale 2]

The display cannot be read back, so the Pi redraws the rows it last sent (GET /screen?row=N on the status server, port 80)
and this script assembles them. Standard library only. Default output: screenshots/screen.png.
"""
import argparse, os, struct, sys, time, urllib.request, zlib

ROW_H = 8           # lines per answer (half a 16 px row); the width (320/480 landscape, 240/320 portrait) comes from the first


def get(host, path):
    return urllib.request.urlopen("http://%s%s" % (host, path), timeout=10).read()


def png(rows, scale):
    raw = bytearray()
    for line in rows:
        px = bytearray()
        for x in range(0, len(line), 2):
            v = (line[x] << 8) | line[x + 1]                      # RGB565, high byte first
            r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
            px += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))) * scale
        raw += (b"\0" + bytes(px)) * scale                        # filter byte 0 on every scanline
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]) // 2 * scale, len(rows) * scale, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default="screenshots/screen.png")
    ap.add_argument("--host", default="192.168.1.250")

    ap.add_argument("--scale", type=int, default=2)

    args = ap.parse_args()

    lines = []
    W = None
    row = 0
    while True:                                                   # until the Pi says there is no such row
        data = get(args.host, "/screen?row=%d&half=%d" % (row // 2, row % 2))
        if W is None:
            if not data or len(data) % (ROW_H * 2):
                sys.exit("the Pi said: " + data[:80].decode("latin-1"))
            W = len(data) // (ROW_H * 2)
        elif len(data) != W * ROW_H * 2:
            break
        lines += [data[y * W * 2:(y + 1) * W * 2] for y in range(ROW_H)]
        row += 1
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    open(args.out, "wb").write(png(lines, args.scale))
    print("saved", args.out)


if __name__ == "__main__":
    main()
