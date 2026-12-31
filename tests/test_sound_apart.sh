#!/bin/bash
# The host stands still seven times, for up to 0.4 s, while a DOS program holds a steady tone: with the MIDIDOS engine, whose sound a thread of its own fetches, no 5 ms of it may be silent.
# (The last 0.2 s are left out: the host ends there.)
# usage: tests/test_sound_apart.sh FOLDER     FOLDER has mididos (make host SYNTH=1 ENGINE=1 OUT=FOLDER) and mididos_libretro.so (the branch `ios`, host/libretro). Needs Docker, nasm and Python
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"; D=$(cd "${1:-$REPO/build/linux-engine}" && pwd)
[ -f "$D/mididos_libretro.so" ] || { echo "no MIDIDOS engine in $D: skipped"; exit 0; }
T=$(mktemp -d "$REPO/build/sound-apart.XXXXXX"); trap 'rm -rf "${T:?}"' EXIT; mkdir "$T/c"
printf 'org 100h\nmov al,0b6h\nout 43h,al\nmov ax,2712\nout 42h,al\nmov al,ah\nout 42h,al\nin al,61h\nor al,3\nout 61h,al\nw: hlt\njmp w\n' > "$T/tone.asm"; nasm -f bin "$T/tone.asm" -o "$T/c/TONE.COM"
{ sed '/^\[autoexec\]/,$d' "$REPO/config/r36s.conf"; printf '[autoexec]\nmount c /t/c\nc:\nTONE.COM\n'; } > "$T/x.conf"
{ at=5000; for ms in 60 80 120 160 200 300 400; do echo "$at stall $ms 0"; at=$((at + 1200)); done; echo "14500 end 0 0"; } > "$T/pad"
docker run --rm --platform linux/arm64 -v "$T":/t -v "$D":/e:ro -e MIDIDOS_PAD_SCRIPT=/t/pad -e SDL_VIDEODRIVER=dummy -e SDL_AUDIODRIVER=disk -e SDL_DISKAUDIOFILE=/t/out.raw -e SDL_DISKAUDIODELAY=22 mididos-build \
  timeout 40 /e/mididos --core /e/mididos_libretro.so --soundfont none ${HOW:-} /t/x.conf > "$T/log" 2>&1 || { tail -5 "$T/log"; echo "BAD  the host ended with an error"; exit 1; }
python3 -I - "$T/out.raw" <<'P'
import array, sys
h = array.array('h', open(sys.argv[1], 'rb').read())[::2]; w = 220; loud = [max(map(abs, h[i * w:i * w + w])) >= 300 for i in range(len(h) // w)]
if True not in loud: sys.exit('BAD  no tone at all')
tone = loud[loud.index(True):-40]; quiet = tone.count(False)
print(('ok  ' if not quiet and len(tone) > 1500 else 'BAD '), f'{len(tone) * w / 44100:.1f} s of a tone while the host stood still seven times: {quiet} silent moments of 5 ms')
sys.exit(quiet > 0 or len(tone) <= 1500)
P
