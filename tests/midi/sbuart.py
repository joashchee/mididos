"""Writes SBUART.COM: puts the Sound Blaster's DSP in MIDI UART mode (command 35h, with interrupt), writes the bytes 90 3C 64 to it, waits for
three bytes to arrive by the DSP and writes them back out, then leaves UART mode with a DSP reset. SPDX-License-Identifier: GPL-2.0-or-later

    python3 sbuart.py FOLDER
"""
import struct, sys
from pathlib import Path

put = bytes([0x50, 0xEC, 0xA8, 0x80, 0x75, 0xFB, 0x58, 0xEE, 0xC3])     # push ax; L: in al,dx; test al,80h; jnz L; pop ax; out dx,al; ret
code = bytearray()
calls = []
def op(*b): code.extend(b)
def call_put(): calls.append(len(code)); op(0xE8, 0, 0)
op(0xBA, 0x2C, 0x02)                                   # mov dx,022Ch
for v in (0x35, 0x90, 0x3C, 0x64):
    op(0xB0, v); call_put()                            # mov al,v; call put
op(0xB9, 0x03, 0x00)                                   # mov cx,3
again = len(code)
op(0xBA, 0x2E, 0x02)                                   # mov dx,022Eh   (read status)
loop = len(code)
op(0xEC, 0xA8, 0x80, 0x74, 0)                          # L: in al,dx; test al,80h; jz L
code[-1] = (loop - len(code)) & 0xFF
op(0xBA, 0x2A, 0x02, 0xEC, 0x88, 0xC3)                 # mov dx,022Ah; in al,dx; mov bl,al
op(0xBA, 0x2C, 0x02, 0x88, 0xD8); call_put()           # mov dx,022Ch; mov al,bl; call put
op(0xE2, 0); code[-1] = (again - len(code)) & 0xFF     # loop again
op(0xBA, 0x26, 0x02, 0xB0, 0x01, 0xEE, 0xB0, 0x00, 0xEE)   # mov dx,0226h; mov al,1; out dx,al; mov al,0; out dx,al  (DSP reset)
op(0xB8, 0x00, 0x4C, 0xCD, 0x21)                       # mov ax,4C00h; int 21h
base = len(code)
for at in calls:
    rel = base - (at + 3)
    code[at + 1:at + 3] = struct.pack("<h", rel)
code.extend(put)
Path(sys.argv[1], "SBUART.COM").write_bytes(bytes(code))
