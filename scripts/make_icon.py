#!/usr/bin/env python3
"""Draws the app icon (a player in a Santa hat, on snow at dusk) as a PNG or Windows .ico.
Given a folder, writes the two layers of the Android icon there."""
import os, struct, sys, zlib

N, SCALE = 32, 32  # 32x32 pixel art, saved at 1024x1024
px = [[(0, 0, 0, 0)] * N for _ in range(N)]

def put(x, y, c):
    if 0 <= x < N and 0 <= y < N:
        px[y][x] = c + (255,)

# rounded tile: dusk sky over snow
for y in range(3, 29):
    for x in range(3, 29):
        dx, dy = max(8 - x, x - 23, 0), max(8 - y, y - 23, 0)
        if dx * dx + dy * dy <= 30:
            sky = (48 + y * 2, 38 + y, 78 + y * 2)
            put(x, y, sky if y < 22 else (222, 228, 246))
for x, y in [(7, 8), (24, 6), (22, 12), (8, 17), (25, 18), (11, 5)]:
    put(x, y, (255, 255, 255))
back, px = px, [[(0, 0, 0, 0)] * N for _ in range(N)]
# shadow, pyramid body (lit on the left), sphere head
for x in range(10, 25):
    put(x, 26, (176, 184, 214))
for y in range(16, 27):
    half = (y - 15) * 7 // 11
    for x in range(16 - half, 16 + half + 1):
        put(x, y, (226, 72, 72) if x <= 16 else (158, 40, 58))
for y in range(9, 18):
    for x in range(11, 22):
        if (x - 16) ** 2 + (y - 13) ** 2 <= 19:
            put(x, y, (255, 224, 196) if x + y < 29 else (224, 172, 148))
put(14, 13, (48, 34, 58)); put(18, 13, (48, 34, 58))
# hat
for y, (a, b) in enumerate([(17, 19), (14, 20), (13, 20), (12, 21)], start=5):
    for x in range(a, b + 1):
        put(x, y, (214, 52, 60))
for x in range(11, 22):
    put(x, 9, (250, 246, 238))
for x, y in [(20, 5), (21, 5), (20, 4), (21, 4)]:
    put(x, y, (250, 246, 238))

front, px = px, [[f if f[3] else b for f, b in zip(*rows)] for rows in zip(px, back)]

def png(scale, px=px):
    N = len(px)
    rows = b"".join(b"\0" + b"".join(bytes(p) * scale for p in row) for row in px for _ in range(scale))
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N * scale, N * scale, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))

def bitmap(size):
    """The older format resource compilers expect for small icons."""
    out = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    for y in reversed(range(size)):
        for x in range(size):
            r, g, b, a = px[y * N // size][x * N // size]
            out += bytes((b, g, r, a))
    return out + bytes((size + 31) // 32 * 4 * size)

def ico():
    images = [(s, bitmap(s)) for s in (16, 32, 64)] + [(256, png(8))]
    head, body, at = struct.pack("<HHH", 0, 1, len(images)), b"", 6 + 16 * len(images)
    for size, data in images:
        head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), at + len(body))
        body += data
    return head + body

def android(folder):
    """Android cuts its own shape out of a larger picture, so the sky and snow go on to the edges."""
    wide = 48
    pad = (wide - N) // 2
    def sky(x, y):
        return (min(48 + y * 2, 92), min(38 + y, 60), min(78 + y * 2, 122), 255) if y < 22 else (222, 228, 246, 255)
    below = [[sky(x - pad, max(y - pad, 0)) for x in range(wide)] for y in range(wide)]
    for x, y in [(15, 16), (32, 14), (33, 21), (15, 25), (11, 9), (38, 27), (27, 7), (40, 12), (6, 20)]:
        below[y][x] = (255, 255, 255, 255)
    above = [[front[y - pad][x - pad] if 0 <= x - pad < N and 0 <= y - pad < N else (0, 0, 0, 0) for x in range(wide)] for y in range(wide)]
    for name, layer in ("background", below), ("foreground", above):
        with open(os.path.join(folder, f"icon_{name}.png"), "wb") as f:
            f.write(png(9, layer))

if os.path.isdir(sys.argv[1]):
    android(sys.argv[1])
else:
    with open(sys.argv[1], "wb") as f:
        f.write(ico() if sys.argv[1].endswith(".ico") else png(SCALE))
