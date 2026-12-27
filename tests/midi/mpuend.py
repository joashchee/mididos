"""Writes MPUEND.COM: plays one track in the MPU-401's intelligent mode, a note and then the data end mark FCh, waits until the MPU-401 says that all tracks
have ended, and gives STOP PLAY with MIDI Stop (05h). The mark is between the program and the MPU-401, so MIDI OUT gets one FCh, the last command's.
SPDX-License-Identifier: GPL-2.0-or-later

    python3 mpuend.py FOLDER
"""
import struct, sys
from pathlib import Path

code = bytearray()
fix = []          # (position, label)
labels = {}
def op(*b): code.extend(b)
def call(label): op(0xE8); fix.append((len(code), "rel:" + label)); code.extend(b"\0\0")
def short(opcode, label): op(opcode); fix.append((len(code), "rel8:" + label)); code.append(0)
def here(name): labels[name] = len(code)
def command(c): op(0xBA, 0x31, 0x03, 0xB0, c, 0xEE); call("ack")      # mov dx,331h; mov al,c; out dx,al; its acknowledge
def data(*bytes_):
    for b in bytes_: op(0xBA, 0x30, 0x03, 0xB0, b, 0xEE)              # mov dx,330h; mov al,b; out dx,al

command(0xFF)                                   # reset
command(0xEC); data(0x01)                       # active tracks: the first
command(0xB8)                                   # clear play counters
op(0x31, 0xDB)                                  # xor bx,bx  (how many times the track has been asked for)
op(0xBA, 0x31, 0x03, 0xB0, 0x0A, 0xEE)          # mov dx,331h; mov al,0Ah; out dx,al  (start play, MIDI Start); its acknowledge is passed over below
here("next")
call("wait")
op(0x3C, 0xFC); short(0x74, "ended")            # cmp al,0FCh; je ended
op(0x3C, 0xF0); short(0x75, "next")             # cmp al,0F0h; jne next
op(0x43, 0x83, 0xFB, 0x01); short(0x75, "end")  # inc bx; cmp bx,1; jne end
data(0x10, 0x90, 0x3C, 0x64); short(0xEB, "next")
here("end")
data(0x10, 0xFC); short(0xEB, "next")
here("ended")
command(0x05)                                   # stop play, MIDI Stop
op(0xB8, 0x00, 0x4C, 0xCD, 0x21)                # mov ax,4C00h; int 21h
here("ack")                                     # waits for the acknowledge FEh
call("wait"); op(0x3C, 0xFE); short(0x75, "ack"); op(0xC3)
here("wait")                                    # waits for a byte on the data port and returns it in al
op(0x52, 0xBA, 0x31, 0x03)                      # push dx; mov dx,331h
here("w1"); op(0xEC, 0xA8, 0x80); short(0x75, "w1")   # in al,dx; test al,80h; jnz w1
op(0xBA, 0x30, 0x03, 0xEC, 0x5A, 0xC3)          # mov dx,330h; in al,dx; pop dx; ret
for pos, lab in fix:
    if lab.startswith("rel8:"):
        d = labels[lab[5:]] - (pos + 1); assert -128 <= d <= 127, lab
        code[pos] = d & 0xFF
    else:
        code[pos:pos + 2] = struct.pack("<h", labels[lab[4:]] - (pos + 2))
Path(sys.argv[1], "MPUEND.COM").write_bytes(bytes(code))
