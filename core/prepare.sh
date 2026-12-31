#!/bin/sh
# Applies MIDIDOS's changes to an unpacked DOSBox Pure source tree (see NOTICE). Every build runs it; running it again does nothing.
#   core/prepare.sh SOURCE_DIR
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${1:?usage: prepare.sh SOURCE_DIR}
[ -f "$SRC/keyb2joypad.h" ] || { echo "prepare: $SRC is not a DOSBox Pure source tree" >&2; exit 1; }
# the Keyb2Joypad data has no licence that passes on: empty tables instead, and its source form and converter removed
cmp -s "$HERE/keyb2joypad-empty.cpp" "$SRC/keyb2joypad.cpp" || cp "$HERE/keyb2joypad-empty.cpp" "$SRC/keyb2joypad.cpp"
rm -f "$SRC/keyb2joypad.yml" "$SRC/keyb2joypad-yml-to-c.js"
# tell the host which program is running, for its keymap (core/program-hook.patch)
grep -q mididos_program "$SRC/src/dos/dos_execute.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/program-hook.patch"
# long file names (INT 21h AH=71h): our source beside the core's, and the call to it (core/lfn.patch)
cmp -s "$HERE/lfn.cpp" "$SRC/src/dos/mididos_lfn.cpp" || cp "$HERE/lfn.cpp" "$SRC/src/dos/mididos_lfn.cpp"
grep -q mididos_lfn_call "$SRC/src/dos/dos.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/lfn.patch"
# a repeated string instruction costs the recompiler a cycle an element, as it does the interpreter (core/rep-cycles.patch)
grep -q 'mididos: REP' "$SRC/src/cpu/core_dynrec/operators.h" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/rep-cycles.patch"
# the same instructions counted, for the host's report (core/rep-count.patch)
grep -q mididos_rep_elements "$SRC/src/cpu/core_dynrec/operators.h" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/rep-count.patch"
# a .conf that ends before the first video frame is not started a second time (core/first-exit.patch)
grep -q 'mididos: a .conf whose autoexec' "$SRC/dosbox_pure_libretro.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/first-exit.patch"
# the frontend's MIDI input reaches the DOS program through the MPU-401 (core/midi-in.patch)
grep -q 'mididos: MIDI in' "$SRC/src/hardware/mpu401.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/midi-in.patch"
# the Sound Blaster's MIDI UART mode (DSP 34h-37h): bytes out and in, with its interrupt (core/sb-midi-uart.patch)
grep -q 'mididos_sb_uart' "$SRC/src/hardware/sblaster.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/sb-midi-uart.patch"
# MIDIDOS_TRACE_MPU: say every MPU-401 command a program gives (core/mpu-trace.patch)
grep -q 'MIDIDOS_TRACE_MPU' "$SRC/src/hardware/mpu401.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/mpu-trace.patch"
# MIDI System Exclusive from MIDI in reaches a program in the MPU-401's intelligent mode after EXCLUSIVE TO HOST : ON, $97 (core/mpu-sysex-in.patch)
grep -q 'mididos_excl_host\|mididos_mpu_record' "$SRC/src/hardware/mpu401.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/mpu-sysex-in.patch"
# the mark that ends a track in the MPU-401's intelligent mode is not sent out as a MIDI Stop (core/mpu-end-mark.patch)
grep -q 'mididos: the data end mark' "$SRC/src/hardware/mpu401.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/mpu-end-mark.patch"
# recording in the MPU-401's intelligent mode, and the rest of what MIDI IN gives a program there: our source and the calls to it (core/mpu-record.patch)
cmp -s "$HERE/mpu_record.h" "$SRC/src/hardware/mididos_mpu_record.h" || { cp "$HERE/mpu_record.h" "$SRC/src/hardware/mididos_mpu_record.h"; touch "$SRC/src/hardware/mpu401.cpp"; }
grep -q 'mididos_mpu_record' "$SRC/src/hardware/mpu401.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/mpu-record.patch"
# a file in a mounted folder keeps the date a program sets on it, INT 21h AX=5701h (core/file-date.patch)
grep -q mididos_set_file_date "$SRC/src/dos/drive_local.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/file-date.patch"
# on a Mac with Apple silicon the recompiler uses MAP_JIT memory, so it runs under the hardened runtime (core/mac-jit.patch)
grep -q 'mididos: MAP_JIT' "$SRC/src/cpu/dyn_cache.h" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/mac-jit.patch"
# the cell screen (INT 2Fh AX=E1xxh): our source and its glyph tables beside the core's, and the call to it (core/cells.patch)
cmp -s "$HERE/cells.cpp" "$SRC/src/dos/mididos_cells.cpp" || cp "$HERE/cells.cpp" "$SRC/src/dos/mididos_cells.cpp"
FONT=$(mktemp "${TMPDIR:-/tmp}/mm-font.XXXXXX"); sh "$HERE/cells-font.sh" > "$FONT"
if ! cmp -s "$FONT" "$SRC/src/dos/mididos_cells_font.h"; then cat "$FONT" > "$SRC/src/dos/mididos_cells_font.h"; touch "$SRC/src/dos/mididos_cells.cpp"; fi
rm -f "$FONT"
grep -q mididos_cells_multiplex "$SRC/src/dos/dos_misc.cpp" || patch -p1 -s --no-backup-if-mismatch -d "$SRC" < "$HERE/cells.patch"
