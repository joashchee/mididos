#!/usr/bin/env python3
# Draws the app's icon, a MIDI socket with a DOS prompt in it, into app/Assets.xcassets: the usual one, a dark one (no background: the
# system puts its own behind it) and a grey one for the system to tint. 1024 pixels square; the system rounds the corners and makes the small sizes.
# --check: only says whether the files are what this draws. Nothing but Python is needed.
import math, pathlib, struct, sys, zlib
N = 1024
OUT = pathlib.Path(__file__).resolve().parent.parent / 'app/Assets.xcassets/AppIcon.appiconset'
RING, FACE, PIN, PROMPT = range(4)

# a shape gives the distance to its edge, less than 0 inside; with it the box outside which it need not be asked
def disc(cx, cy, r): return (cx - r, cy - r, cx + r, cy + r), lambda x, y: math.hypot(x - cx, y - cy) - r
def stroke(ax, ay, bx, by, r):
    vx, vy = bx - ax, by - ay; long = vx * vx + vy * vy
    def far(x, y):
        t = min(1, max(0, ((x - ax) * vx + (y - ay) * vy) / long))
        return math.hypot(x - ax - t * vx, y - ay - t * vy) - r
    return (min(ax, bx) - r, min(ay, by) - r, max(ax, bx) + r, max(ay, by) + r), far
def block(x0, y0, x1, y1, r):
    def far(x, y):
        dx, dy = max(x0 - x, x - x1) + r, max(y0 - y, y - y1) + r
        return math.hypot(max(dx, 0), max(dy, 0)) + min(max(dx, dy), 0) - r
    return (x0, y0, x1, y1), far

SHAPES = [(RING, disc(512, 512, 382)), (FACE, disc(512, 512, 322)), (RING, block(458, 780, 566, 872, 20))]
SHAPES += [(PIN, disc(512 - 218 * math.cos(math.radians(a)), 500 - 218 * math.sin(math.radians(a)), 48)) for a in range(0, 181, 45)]
SHAPES += [(PROMPT, stroke(*s, 26)) for s in ((384, 560, 480, 636), (480, 636, 384, 712), (534, 712, 650, 712))]

NIGHT = ((0x26, 0x2C, 0x4A), (0x10, 0x12, 0x20))
LOOKS = {'icon.png': (NIGHT, [(0xE8, 0xE4, 0xD8), (7, 8, 14), (0xFF, 0xB0, 0x2E), (0x5C, 0xF0, 0x7A)]),
         'icon-dark.png': (None, [(0xC9, 0xC5, 0xBA), (7, 8, 14), (0xFF, 0xB0, 0x2E), (0x5C, 0xF0, 0x7A)]),
         'icon-tinted.png': (((0, 0, 0), (0, 0, 0)), [(0xA0,) * 3, (10,) * 3, (0xD0,) * 3, (0xFF,) * 3])}

def covered():                                                  # for each row: (x, which, how much), in the order they are painted
    rows = [[] for _ in range(N)]
    for which, ((x0, y0, x1, y1), far) in SHAPES:
        for y in range(max(0, int(y0) - 1), min(N, int(y1) + 2)):
            for x in range(max(0, int(x0) - 1), min(N, int(x1) + 2)):
                k = 0.5 - far(x + 0.5, y + 0.5)
                if k > 0: rows[y].append((x, which, min(1, k)))
    return rows
def png(rows, ground, colours):
    data = bytearray()
    for y, row in enumerate(rows):
        t = (y + 0.5) / N
        line = [[a + (b - a) * t for a, b in zip(*ground)] + [1] for _ in range(N)] if ground else [[0, 0, 0, 0] for _ in range(N)]
        for x, which, k in row:
            p, c = line[x], colours[which]; a = k + p[3] * (1 - k)
            for i in range(3): p[i] = (c[i] * k + p[i] * p[3] * (1 - k)) / a
            p[3] = a
        data.append(0)
        for p in line: data += bytes([round(p[0]), round(p[1]), round(p[2])] + ([] if ground else [round(p[3] * 255)]))
    def part(kind, body): return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    return bytes(data), b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', N, N, 8, 2 if ground else 6, 0, 0, 0)) + part(b'sRGB', b'\0') + part(b'IDAT', zlib.compress(bytes(data), 9)) + part(b'IEND', b'')
def pixels(file):                                               # of a PNG as made above: packed bytes differ from one zlib to another
    b, at, body = file.read_bytes(), 8, b''
    while at < len(b):
        n = struct.unpack('>I', b[at:at + 4])[0]
        if b[at + 4:at + 8] == b'IDAT': body += b[at + 8:at + 8 + n]
        at += n + 12
    return zlib.decompress(body)

rows, bad = covered(), 0
for name, look in LOOKS.items():
    data, file = png(rows, *look)
    if '--check' in sys.argv:
        if not (OUT / name).exists() or pixels(OUT / name) != data: print(f'draw-icon: {name} is not what scripts/draw-icon.py draws'); bad = 1
    else: (OUT / name).write_bytes(file); print(OUT / name)
sys.exit(bad)
