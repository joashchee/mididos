"""The zips test_archives.sh unpacks, good and bad. SPDX-License-Identifier: GPL-2.0-or-later

    python3 make.py FOLDER
"""
import stat
import sys
import zipfile
from pathlib import Path

W = Path(sys.argv[1])
TEXT = b"hello from a zip\r\n" * 500

with zipfile.ZipFile(W / "good.zip", "w") as z:
    z.writestr("GAME/", b"")
    z.writestr("GAME/PLAY.BAT", TEXT, compress_type=zipfile.ZIP_DEFLATED)
    z.writestr("GAME/DATA/STORED.DAT", TEXT, compress_type=zipfile.ZIP_STORED)
    z.writestr("EMPTY.TXT", b"", compress_type=zipfile.ZIP_DEFLATED)
    z.comment = b"a comment after the end record"

for name, path in (("up", "../OUTSIDE.TXT"), ("deep", "A/../../OUTSIDE.TXT"), ("root", "/OUTSIDE.TXT"), ("back", "..\\OUTSIDE.TXT")):
    with zipfile.ZipFile(W / f"{name}.zip", "w") as z:
        z.writestr("FIRST.TXT", b"first")
        info = zipfile.ZipInfo("x")
        info.filename = path
        z.writestr(info, b"no")

with zipfile.ZipFile(W / "link.zip", "w") as z:
    info = zipfile.ZipInfo("LINK")
    info.external_attr = (stat.S_IFLNK | 0o777) << 16
    z.writestr(info, "/etc")

good = (W / "good.zip").read_bytes()
(W / "cut.zip").write_bytes(good[: len(good) // 2])

# a file that says it is smaller than what it unpacks to
with zipfile.ZipFile(W / "liar.zip", "w") as z:
    z.writestr("BIG.TXT", TEXT, compress_type=zipfile.ZIP_DEFLATED)
liar = bytearray((W / "liar.zip").read_bytes())
at = liar.index(b"PK\x01\x02")
liar[at + 24:at + 28] = (10).to_bytes(4, "little")
(W / "liar.zip").write_bytes(liar)

# everything in one folder, twice: as a program that comes with the app, and its update
for name, text in (("one folder", b"first"), ("one folder 2", b"second")):
    with zipfile.ZipFile(W / f"{name}.zip", "w") as z:
        z.writestr("PLAYER/PLAY.BAT", text)
        z.writestr("PLAYER/DATA/SONG.TXT", text)
