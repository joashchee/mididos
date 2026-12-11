#!/bin/sh
# The speed test's runner on this Mac, with the interpreter core that iPhone and iPad are limited to.
# Needs scripts/build-core-apple.sh macos. With IOCHECK_DIR=<folder holding IOCHECK.EXE> it also runs IO Checker's self-run
# (about 3 minutes). Says nothing about an iPhone or iPad.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
CORE="$REPO/build/apple/dosbox_pure_libretro.dylib"
[ -f "$CORE" ] || { echo "build first: scripts/build-core-apple.sh macos" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/mm-runner.XXXXXX")
trap 'rm -rf "$T"' EXIT
cc -O2 -Wall -Wextra -Wno-unused-parameter -I"$REPO/build/dosbox-pure/libretro-common/include" \
	"$REPO/host/apple/SpeedTest/runner.c" "$REPO/host/apple/SpeedTest/cli.c" -o "$T/cli"

# the machine of config/r36s.conf, with the interpreter
conf() { # folder, command
	sed 's/^core = dynamic$/core = normal/' "$REPO/config/r36s.conf"
	printf '\n[autoexec]\n@echo off\nmount c "%s"\nc:\n%s\nexit\n' "$1" "$2"
}
failed=0
chk() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; failed=1; fi; }

mkdir "$T/c"
# PAUSE waits for a key that never comes, so the time limit ends the run
conf "$T/c" 'echo hello>HELLO.TXT
pause' > "$T/hello.conf"
"$T/cli" "$CORE" "$T/hello.conf" "$T" 5 > "$T/hello.log" 2>&1 || true
chk "a DOS command runs and writes its file" "grep -q hello '$T/c/HELLO.TXT'"
chk "the run reports its figures" "grep -q '^ran [0-9]* s, ' '$T/hello.log'"

if [ -n "${IOCHECK_DIR:-}" ]; then
	cp -R "$IOCHECK_DIR" "$T/io"; rm -f "$T/io/IOCHECK.TXT"
	conf "$T/io" 'IOCHECK /A' > "$T/io.conf"
	"$T/cli" "$CORE" "$T/io.conf" "$T" 400 > "$T/io.log" 2>&1 || true
	chk "IO Checker's self-run finishes and writes its report" "grep -q '^all + speaker + LPT 16 ' '$T/io/IOCHECK.TXT'"
	cat "$T/io/IOCHECK.TXT" 2>/dev/null || true
	grep '^ran ' "$T/io.log" || tail -5 "$T/io.log"
fi
exit $failed
