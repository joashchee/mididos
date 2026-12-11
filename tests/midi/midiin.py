"""Writes MIDIIN.COM: puts the MPU-401 in UART mode, takes the first three bytes that arrive by its interrupt (IRQ 9) and
writes them to MIDIIN.BIN. SPDX-License-Identifier: GPL-2.0-or-later

    python3 midiin.py FOLDER
"""
import struct
import sys
from pathlib import Path

code = bytearray()
labels, words, jumps = {}, [], []


def op(*b):
    code.extend(b)


def addr(label):                      # a 16-bit address, filled in at the end
    words.append((len(code), label))
    code.extend(b"\0\0")


def jump(opcode, label):              # a short jump
    op(opcode, 0)
    jumps.append((len(code) - 1, label))


def label(name):
    labels[name] = len(code)


op(0xB8, 0x71, 0x25, 0xBA); addr("handler"); op(0xCD, 0x21)     # set INT 71h (IRQ 9)
op(0xBA, 0x31, 0x03, 0xB0, 0x3F, 0xEE)                          # UART mode
label("wait")
op(0x80, 0x3E); addr("count"); op(0x03)                         # cmp byte [count],3
jump(0x72, "wait")                                              # jb
op(0xB4, 0x3C, 0x31, 0xC9, 0xBA); addr("name"); op(0xCD, 0x21)  # create
op(0x89, 0xC3, 0xB4, 0x40, 0xB9, 0x03, 0x00, 0xBA); addr("buf"); op(0xCD, 0x21)
op(0xB4, 0x3E, 0xCD, 0x21, 0xCD, 0x20)                          # close, end

label("handler")
op(0x50, 0x53, 0x52, 0x1E, 0x0E, 0x1F)                          # push ax bx dx ds; ds = cs
label("more")
op(0xBA, 0x31, 0x03, 0xEC, 0xA8, 0x80)                          # status: bit 7 set means nothing to read
jump(0x75, "done")
op(0xBA, 0x30, 0x03, 0xEC, 0x3C, 0xFE)                          # data; FEh is the acknowledgement
jump(0x74, "more")
op(0x8A, 0x1E); addr("count"); op(0x30, 0xFF, 0x80, 0xFB, 0x03) # bx = count; full?
jump(0x73, "more")
op(0x88, 0x87); addr("buf"); op(0xFE, 0x06); addr("count")      # keep it
jump(0xEB, "more")
label("done")
op(0xB0, 0x20, 0xE6, 0xA0, 0xE6, 0x20)                          # end of interrupt, both controllers
op(0x1F, 0x5A, 0x5B, 0x58, 0xCF)                                # pop, iret

label("count"); op(0)
label("buf"); op(0, 0, 0)
label("name"); code.extend(b"MIDIIN.BIN\0")

for at, name in words:
    code[at:at + 2] = struct.pack("<H", 0x100 + labels[name])
for at, name in jumps:
    code[at] = (labels[name] - (at + 1)) & 0xFF
Path(sys.argv[1], "MIDIIN.COM").write_bytes(code)
