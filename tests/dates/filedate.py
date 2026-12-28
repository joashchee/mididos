"""A DOS program that sets a file's date (INT 21h AX=5701h), and the check of what the mounted folder has afterwards.

    python3 filedate.py build FOLDER       writes FOLDER/FILEDATE.COM
    python3 filedate.py check FOLDER       after it ran there as C:, then COPY SET.TXT COPIED.TXT; the host's clock was in UTC

It makes SET.TXT, writes two bytes, sets 1994-03-15 12:34:56, reads the date back into BACK.BIN through the open file, and closes it.
"""
import calendar
import struct
import sys
from pathlib import Path

TIME = 12 << 11 | 34 << 5 | 56 // 2
DATE = (1994 - 1980) << 9 | 3 << 5 | 15
WANT = calendar.timegm((1994, 3, 15, 12, 34, 56))


def program():
    code, fix, data = bytearray(), [], {"name": b"SET.TXT\0", "back": b"BACK.BIN\0", "hi": b"hi", "got": bytes(4)}

    def put(*parts):
        for p in parts:
            if isinstance(p, str):                         # the address of a piece of data
                fix.append((len(code), p))
                p = b"\0\0"
            code.extend(p)

    dos = b"\xcd\x21"
    put(b"\xb4\x3c\x31\xc9\xba", "name", dos, b"\x89\xc3")                    # create; mov bx,ax
    put(b"\xb4\x40\xb9\x02\x00\xba", "hi", dos)                               # write
    put(b"\xb8\x01\x57\xb9", struct.pack("<H", TIME), b"\xba", struct.pack("<H", DATE), dos)
    put(b"\xb8\x00\x57\x31\xc9\x31\xd2", dos, b"\x89\x0e", "got", b"\x89\x16", "got+2")
    put(b"\xb4\x3e", dos)                                                     # close
    put(b"\xb4\x3c\x31\xc9\xba", "back", dos, b"\x89\xc3")
    put(b"\xb4\x40\xb9\x04\x00\xba", "got", dos, b"\xb4\x3e", dos, b"\xb8\x00\x4c", dos)
    where = {}
    for key, value in data.items():
        where[key] = 0x100 + len(code)
        code.extend(value)
    for at, key in fix:
        key, _, add = key.partition("+")
        code[at:at + 2] = struct.pack("<H", where[key] + int(add or 0))
    return bytes(code)


def check(folder):
    back = struct.unpack("<2H", (folder / "BACK.BIN").read_bytes())
    answers = [("the date is read back through the open file", back == (TIME, DATE)),
               ("the file has the date", int((folder / "SET.TXT").stat().st_mtime) == WANT),
               ("COPY keeps it", int((folder / "COPIED.TXT").stat().st_mtime) == WANT),
               ("a file whose date was not set has today's", (folder / "BACK.BIN").stat().st_mtime > WANT + 86400)]
    for text, right in answers:
        print("ok  " if right else "WRONG", text)
    return all(right for _, right in answers)


if __name__ == "__main__":
    where = Path(sys.argv[2])
    if sys.argv[1] == "build":
        (where / "FILEDATE.COM").write_bytes(program())
    else:
        sys.exit(0 if check(where) else 1)
