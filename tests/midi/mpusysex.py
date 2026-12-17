"""Writes MPUSYX.COM: resets the MPU-401, gives it command 97h (EXCLUSIVE TO HOST : ON), reads the nine bytes that follow (the MPU-401's mark FFh,
then a SysEx message of eight bytes: F0 ... F7) from the data port as they arrive, and writes them to MPUSYX.BIN. SPDX-License-Identifier: GPL-2.0-or-later

    python3 mpusysex.py FOLDER
"""
import struct, sys
from pathlib import Path

code = bytearray()
fix = []          # (position, label) 16-bit absolute addresses
labels = {}
def op(*b): code.extend(b)
def ref(label): fix.append((len(code), label)); code.extend(b"\0\0")
def call(label): op(0xE8); fix.append((len(code), "rel:" + label)); code.extend(b"\0\0")
def here(name): labels[name] = len(code)

op(0xBA, 0x31, 0x03, 0xB0, 0xFF, 0xEE)          # mov dx,331h; mov al,0FFh; out dx,al  (reset)
call("wait")                                    # its acknowledge
op(0xBA, 0x31, 0x03, 0xB0, 0x97, 0xEE)          # mov dx,331h; mov al,97h; out dx,al  (exclusive to host: on)
call("wait")
op(0xB9, 9, 0)                                  # mov cx,9
op(0xBF); ref("buf")                            # mov di,buf
here("again")
call("wait")
op(0x88, 0x05, 0x47)                            # mov [di],al; inc di
op(0xE2); fix.append((len(code), "rel8:again")); code.append(0)   # loop again
op(0xB4, 0x3C, 0x31, 0xC9, 0xBA); ref("name"); op(0xCD, 0x21)       # mov ah,3Ch; xor cx,cx; mov dx,name; int 21h
op(0x89, 0xC3, 0xB4, 0x40, 0xB9, 9, 0, 0xBA); ref("buf"); op(0xCD, 0x21)   # mov bx,ax; mov ah,40h; mov cx,9; mov dx,buf; int 21h
op(0xB4, 0x3E, 0xCD, 0x21, 0xB8, 0x00, 0x4C, 0xCD, 0x21)                   # mov ah,3Eh; int 21h; mov ax,4C00h; int 21h
here("wait")                                    # waits for a byte on the data port and returns it in al
op(0x52, 0xBA, 0x31, 0x03)                      # push dx; mov dx,331h
here("w1"); op(0xEC, 0xA8, 0x80, 0x75); fix.append((len(code), "rel8:w1")); code.append(0)   # in al,dx; test al,80h; jnz w1
op(0xBA, 0x30, 0x03, 0xEC, 0x5A, 0xC3)          # mov dx,330h; in al,dx; pop dx; ret
here("name"); code.extend(b"MPUSYX.BIN\0")
here("buf"); code.extend(b"\0" * 9)
for pos, lab in fix:
    if lab.startswith("rel8:"):
        code[pos] = (labels[lab[5:]] - (pos + 1)) & 0xFF
    elif lab.startswith("rel:"):
        code[pos:pos + 2] = struct.pack("<h", labels[lab[4:]] - (pos + 2))
    else:
        code[pos:pos + 2] = struct.pack("<H", 0x100 + labels[lab])
Path(sys.argv[1], "MPUSYX.COM").write_bytes(bytes(code))
