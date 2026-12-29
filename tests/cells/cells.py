#!/usr/bin/env python3
"""The cell screen's test (core/cells.cpp).  usage: cells.py build FOLDER [SHOWS]  |  cells.py check FOLDER COLS ROWS
build writes CELLS.COM: it asks what screen there is, shows a few cells twice, tries what must be refused, and writes what it got
(RES.BIN) and the video memory (SCREEN.BIN). With SHOWS it also draws the whole screen that many times, for timing by hand.
check compares both with the font's own glyphs."""
import os, struct, sys

RES, CELLS = 0x0F00, 0x2000
MISSING, PAD = 0x3FFFF, 0x10F000                       # a code point the font lacks; pad.btn.A.off


def program(shows):
    c, fix = bytearray(), {}
    def b(*v): c.extend(v)
    def w(v): c.extend(struct.pack("<H", v))
    def store_ax(i): b(0xA3); w(RES + i)               # mov [RES+i], ax
    def store(modrm, i): b(0x89, modrm); w(RES + i)    # mov [RES+i], bx/cx/dx
    def call(ax): b(0xB8); w(ax); b(0xCD, 0x2F)        # mov ax; int 2Fh
    def si(name): b(0xBE); fix[len(c)] = name; w(0)    # mov si, offset
    def copy8(): b(0xB9); w(4); b(0xF3, 0xA5)          # mov cx, 4; rep movsw
    def address():                                     # ebx = cs * 16 + CELLS
        b(0x66, 0x31, 0xDB, 0x8C, 0xCB, 0x66, 0xC1, 0xE3, 0x04, 0x66, 0x81, 0xC3); c.extend(struct.pack("<I", CELLS))
    def show(i, every, size=None):
        if size is None: b(0x8B, 0x0E); w(RES + 8)     # mov cx, [the screen's columns and rows]
        else: b(0xB9); w(size)
        b(0xBA); w(every); call(0xE102); store_ax(i)

    b(0xFC, 0x0E, 0x07)                                # cld; es = cs
    b(0xB8); w(0x4F02); b(0xBB); w(0x101); b(0xCD, 0x10)
    b(0x31, 0xDB, 0x31, 0xD2); call(0xE100); store_ax(0); store(0x1E, 2); store(0x16, 4)
    call(0xE101); store_ax(6); store(0x1E, 8); store(0x0E, 10)
    b(0xBF); w(CELLS); b(0xB9); w(9600); b(0x31, 0xC0, 0xF3, 0xAB)
    b(0xBF); w(CELLS); si("first"); copy8()
    b(0xBF); w(CELLS + 16); si("missing"); copy8()
    b(0xA0); w(RES + 9); b(0x30, 0xE4, 0x89, 0xC7, 0x47, 0xC1, 0xE7, 0x03, 0x81, 0xC7); w(CELLS)    # di = cell cols + 1
    si("pad"); copy8()
    b(0xA0); w(RES + 9); b(0xF6, 0x26); w(RES + 8); b(0x48, 0xC1, 0xE0, 0x03, 0x05); w(CELLS); b(0x89, 0xC7)    # the last cell
    si("last"); copy8()
    address(); show(12, 1)
    # a mark in cell 3, which does not change: the next show must leave it
    b(0xA0); w(RES + 11); b(0xB3, 3, 0xF6, 0xE3, 0x89, 0xC7, 0xB8); w(0xA000); b(0x8E, 0xC0, 0x26, 0xC6, 0x05, 99, 0x0E, 0x07)
    b(0xC6, 0x06); w(CELLS); b(ord("B"))
    address(); show(14, 0)
    if shows:
        b(0xBD); w(shows)                              # mov bp, n
        again = len(c)
        address(); show(22, 1); b(0x4D, 0x75); b((again - (len(c) + 1)) & 0xFF)
        address(); show(22, 1)
    show(16, 0, 0x0101)
    b(0x66, 0xBB); c.extend(struct.pack("<I", 0x200000)); show(18, 0)
    b(0xB4, 0x86, 0xB9); w(0x2D); b(0x31, 0xD2, 0xCD, 0x15)                      # three seconds, for a screenshot
    b(0xB4, 0x3C, 0x31, 0xC9, 0xBA); fix[len(c)] = "screen"; w(0); b(0xCD, 0x21, 0x89, 0xC6)    # create; si = handle
    for bank in range(5):
        b(0xB8); w(0x4F05); b(0x31, 0xDB, 0xBA); w(bank); b(0xCD, 0x10)
        for half in (0, 0x8000):
            b(0x1E, 0xB8); w(0xA000); b(0x8E, 0xD8, 0x89, 0xF3, 0xB4, 0x40, 0xB9); w(0x8000); b(0xBA); w(half); b(0xCD, 0x21, 0x1F)
    b(0x89, 0xF3, 0xB4, 0x3E, 0xCD, 0x21)
    b(0xB8); w(0x0003); b(0xCD, 0x10)
    b(0x8B, 0x0E); w(RES + 8); b(0xBA); w(1); call(0xE102); store_ax(20)
    b(0xB4, 0x3C, 0x31, 0xC9, 0xBA); fix[len(c)] = "res"; w(0); b(0xCD, 0x21, 0x89, 0xC3, 0xB4, 0x40, 0xB9); w(24); b(0xBA); w(RES); b(0xCD, 0x21)
    b(0xCD, 0x20)

    data = {"first": struct.pack("<IBBH", ord("A"), 15, 1, 0), "missing": struct.pack("<IBBH", MISSING, 15, 4, 0),
            "pad": struct.pack("<IBBH", PAD, 14, 2, 0), "last": struct.pack("<IBBH", ord("Z"), 10, 3, 0),
            "screen": b"SCREEN.BIN\0", "res": b"RES.BIN\0"}
    where = {}
    for name, value in data.items():
        where[name] = 0x100 + len(c)
        c.extend(value)
    for at, name in fix.items():
        c[at:at + 2] = struct.pack("<H", where[name])
    assert 0x100 + len(c) < RES
    return bytes(c)


def glyphs(cols):
    repo = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    name = "AnsiappsMono10x20-Regular.bdf" if cols == 64 else "AnsiappsMono-Regular.bdf"
    found, code, rows = {}, None, None
    for line in open(os.path.join(repo, "core", "font", name)):
        key = line.split(" ")[0].strip()
        if key == "ENCODING": code = int(line.split()[1])
        elif key == "BITMAP": rows = []
        elif key == "ENDCHAR": found[code], rows = rows, None
        elif rows is not None: rows.append(int((line.strip() + "00")[:4], 16))
    return found


def check(folder, cols, rows):
    wrong = []
    def expect(what, got, want):
        if got != want: wrong.append(f"{what}: {got} instead of {want}")
    res = struct.unpack("<12H", open(os.path.join(folder, "RES.BIN"), "rb").read())
    screen = open(os.path.join(folder, "SCREEN.BIN"), "rb").read()
    cw, ch = 640 // cols, 480 // rows
    expect("there", (res[0] & 0xFF, res[1], res[2]), (0xFF, 0x414E, 1))
    expect("the screen", (res[3] & 0xFF, res[4], res[5]), (0, cols << 8 | rows, cw << 8 | ch))
    for what, i, want in (("show", 6, 0), ("show what changed", 7, 0), ("wrong size", 8, 1), ("bad address", 9, 3), ("text mode", 10, 2)):
        expect(what, res[i] & 0xFF, want)
    font = glyphs(cols)
    def cell(i):
        x, y = i % cols * cw, i // cols * ch
        return [list(screen[(y + j) * 640 + x:(y + j) * 640 + x + cw]) for j in range(ch)]
    def drawn(code, ink, paper): return [[ink if r & (0x8000 >> x) else paper for x in range(cw)] for r in font[code]]
    expect("B over A", cell(0), drawn(ord("B"), 15, 1))
    expect("a private glyph", cell(cols + 1), drawn(PAD, 14, 2))
    expect("the last cell", cell(cols * rows - 1), drawn(ord("Z"), 10, 3))
    expect("MISSING is not in the font", MISSING in font, False)
    # a smooth bar's cells, U+258F (an eighth) to U+2588 (whole): each fills from the left, and further than the one before
    bar = [set(font[c]) for c in range(0x258F, 0x2587, -1)]
    wide = [bin(max(r)).count("1") for r in bar]
    expect("the eighth blocks", [r == {0xFFFF << 16 - n & 0xFFFF} for r, n in zip(bar, wide)], [True] * 8)
    expect("their widths rise", (wide == sorted(set(wide)), wide[-1]), (True, cw))
    box = cell(2)
    expect("a missing glyph's box", sorted({p for row in box for p in row}), [4, 15])
    expect("an empty cell, and a cell left alone", (cell(1) == [[0] * cw] * ch, cell(3)[0][0]), (True, 99))
    for line in wrong: print(line[:200])
    print(f"{cols}x{rows}: {len(wrong)} wrong")
    return 1 if wrong else 0


if sys.argv[1] == "build":
    open(os.path.join(sys.argv[2], "CELLS.COM"), "wb").write(program(int(sys.argv[3]) if len(sys.argv) > 3 else 0))
else:
    sys.exit(check(sys.argv[2], int(sys.argv[3]), int(sys.argv[4])))
