"""Writes SCALE.COM, a DOS program of our own to try mididos with (for an app reviewer, say): it prints a line, plays a scale
on the PC speaker, and ends at a key. SPDX-License-Identifier: GPL-2.0-or-later

    python3 scale.py FOLDER
"""
import struct
import sys
from pathlib import Path

NOTES = [262, 294, 330, 349, 392, 440, 494, 523]      # C major, in hertz
TEXT = b"mididos test program: a scale on the PC speaker.\r\nPress any key to end.\r\n$"

code = bytearray()
code += b"\xBA\0\0\xB4\x09\xCD\x21"                    # print TEXT
text_at = 1
code += b"\xBE\0\0"                                    # si = the notes
notes_at = len(code) - 2
code += b"\xB9" + struct.pack("<H", len(NOTES))        # cx = how many
loop = len(code)
code += b"\xAD\x89\xC3"                                # bx = next timer divisor
code += b"\xB0\xB6\xE6\x43\x88\xD8\xE6\x42\x88\xF8\xE6\x42"   # timer 2: square wave
code += b"\xE4\x61\x0C\x03\xE6\x61"                    # speaker on
code += b"\x51\xB4\x86\xB9\x04\x00\xBA\x00\x00\xCD\x15\x59"   # wait about a quarter of a second
code += b"\xE2" + struct.pack("b", loop - (len(code) + 2))
code += b"\xE4\x61\x24\xFC\xE6\x61"                    # speaker off
code += b"\xB4\x08\xCD\x21\xCD\x20"                    # wait for a key, end

code[text_at:text_at + 2] = struct.pack("<H", 0x100 + len(code))
code += TEXT
code[notes_at:notes_at + 2] = struct.pack("<H", 0x100 + len(code))
code += b"".join(struct.pack("<H", 1193182 // hz) for hz in NOTES)
Path(sys.argv[1], "SCALE.COM").write_bytes(code)
print("wrote", Path(sys.argv[1], "SCALE.COM"))
