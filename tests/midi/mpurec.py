"""Writes MPUREC.COM: records in the MPU-401's intelligent mode (22h: START RECORD with MIDI Start) until two messages of three bytes have come, each with its
timing byte (the overflows F8h between are passed over), gives STOP RECORD (11h), and writes what came to MPUREC.BIN: the eight bytes, the acknowledge, the
last timing byte and the mark FCh. SPDX-License-Identifier: GPL-2.0-or-later

    python3 mpurec.py FOLDER
"""
import struct, sys
from pathlib import Path

code = bytearray()
fix = []          # (position, label)
labels = {}
def op(*b): code.extend(b)
def ref(label): fix.append((len(code), label)); code.extend(b"\0\0")
def call(label): op(0xE8); fix.append((len(code), "rel:" + label)); code.extend(b"\0\0")
def short(opcode, label): op(opcode); fix.append((len(code), "rel8:" + label)); code.append(0)
def here(name): labels[name] = len(code)
def command(c): op(0xBA, 0x31, 0x03, 0xB0, c, 0xEE)                 # mov dx,331h; mov al,c; out dx,al

command(0xFF); call("wait")
command(0x22); call("wait")
op(0xBF); ref("buf")                            # mov di,buf
op(0xB9, 8, 0)                                  # mov cx,8
here("again")
call("wait")
op(0x3C, 0xF8); short(0x74, "again")            # cmp al,0F8h; je again
op(0x88, 0x05, 0x47); short(0xE2, "again")      # mov [di],al; inc di; loop again
command(0x11)
op(0xB9, 3, 0)                                  # mov cx,3
here("last")
call("wait")
op(0x88, 0x05, 0x47); short(0xE2, "last")
op(0xB4, 0x3C, 0x31, 0xC9, 0xBA); ref("name"); op(0xCD, 0x21)              # mov ah,3Ch; xor cx,cx; mov dx,name; int 21h
op(0x89, 0xC3, 0xB4, 0x40, 0xB9, 11, 0, 0xBA); ref("buf"); op(0xCD, 0x21)  # mov bx,ax; mov ah,40h; mov cx,11; mov dx,buf; int 21h
op(0xB4, 0x3E, 0xCD, 0x21, 0xB8, 0x00, 0x4C, 0xCD, 0x21)                   # mov ah,3Eh; int 21h; mov ax,4C00h; int 21h
here("wait")                                    # waits for a byte on the data port and returns it in al
op(0x52, 0xBA, 0x31, 0x03)                      # push dx; mov dx,331h
here("w1"); op(0xEC, 0xA8, 0x80); short(0x75, "w1")   # in al,dx; test al,80h; jnz w1
op(0xBA, 0x30, 0x03, 0xEC, 0x5A, 0xC3)          # mov dx,330h; in al,dx; pop dx; ret
here("name"); code.extend(b"MPUREC.BIN\0")
here("buf"); code.extend(b"\0" * 11)
for pos, lab in fix:
    if lab.startswith("rel8:"):
        d = labels[lab[5:]] - (pos + 1); assert -128 <= d <= 127, lab
        code[pos] = d & 0xFF
    elif lab.startswith("rel:"):
        code[pos:pos + 2] = struct.pack("<h", labels[lab[4:]] - (pos + 2))
    else:
        code[pos:pos + 2] = struct.pack("<H", 0x100 + labels[lab])
Path(sys.argv[1], "MPUREC.COM").write_bytes(bytes(code))
