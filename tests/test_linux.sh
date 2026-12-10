#!/bin/sh
# Runs the built host (scripts/build-linux.sh) headless in Docker: a DOS batch file writes a file to the mounted folder and the
# program ends by itself. Checks the version, the configuration being taken (8000 cycles, the recompiler) and the refusals.
# With IOCHECK_DIR=<folder holding IOCHECK.EXE> it also runs IO Checker's self-run (about 3 minutes). Says nothing about a real R36S.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$REPO/build/linux/mididos" ] || { echo "build first: scripts/build-linux.sh" >&2; exit 1; }
T="$REPO/build/test"; rm -rf "$T"; mkdir -p "$T/c"
fail=0; chk() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
conf() { cat "$REPO/config/r36s.conf"; printf '\n[autoexec]\n@echo off\nmount c "/t/%s"\nc:\n%s\nexit\n' "$1" "$2"; }
run() { docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout $1 /md/mididos --core /md/dosbox_pure_libretro.so $2" > "$T/log" 2>&1; }

run 10 --version
chk "--version names itself and the core's pin" "grep -q '^mididos $(cat "$REPO/VERSION") (DOSBox Pure ' '$T/log'"
conf c 'echo hello> OUT.TXT' > "$T/t.conf"
rc=0; run 60 "--option dosbox_pure_perfstats=detailed /t/t.conf" || rc=$?
chk "a program that ends at once: its file is written, and mididos ends cleanly (it used to run out of memory)" "[ $rc = 0 ] && grep -q hello '$T/c/OUT.TXT' && grep -q 'ended at once' '$T/log'"
rc=0; run 10 /t/nope.conf || rc=$?
chk "a missing configuration is refused" "[ $rc = 2 ]"
rc=0; run 10 /t/c/OUT.TXT || rc=$?
chk "something that is not a .conf is refused" "[ $rc = 2 ] && grep -q usage '$T/log'"

if [ -n "${IOCHECK_DIR:-}" ]; then
  cp -R "$IOCHECK_DIR" "$T/io"; rm -f "$T/io/IOCHECK.TXT"
  conf io 'IOCHECK /A' > "$T/io.conf"
  rc=0; run 400 "--option dosbox_pure_perfstats=detailed /t/io.conf" || rc=$?
  chk "IO Checker's self-run finishes and writes its report" "[ $rc = 0 ] && grep -q '^all + speaker + LPT 16 ' '$T/io/IOCHECK.TXT'"
  chk "at 8000 cycles on the ARM64 recompiler" "grep -q 'Cycles: 8000 (DynRec)' '$T/log'"
  chk "it found the FM chip, the Sound Blaster 16 and the UltraSound" "grep -q '^Sound found .*OPL3 SoundBlaster UltraSound' '$T/io/IOCHECK.TXT'"
fi
[ $fail = 0 ] && echo "all passed" || echo "SOME FAILED"
exit $fail
