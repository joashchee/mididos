#!/bin/sh
# The speed test's runner on this Mac, with the interpreter core that iPhone and iPad are limited to, and with the recompiler
# under the hardened runtime, as a signed Mac app runs it.
# Needs scripts/build-core-apple.sh macos. With IOCHECK_DIR=<folder holding IOCHECK.EXE> it also runs IO Checker's self-run
# (about 3 minutes). Says nothing about an iPhone or iPad.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
CORE="$REPO/build/apple/dosbox_pure_libretro.dylib"
[ -f "$CORE" ] || { echo "build first: scripts/build-core-apple.sh macos" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/mm-runner.XXXXXX")
trap 'rm -rf "$T"' EXIT
cc -O2 -Wall -Wextra -Wno-unused-parameter -I"$REPO/build/dosbox-pure/libretro-common/include" \
	"$REPO/host/apple/Runner/runner.c" "$REPO/host/apple/SpeedTest/cli.c" -o "$T/cli"

# the machine of config/r36s.conf, with the interpreter
conf() { # folder, command, cpu core
	sed "s/^core = dynamic$/core = ${3:-normal}/" "$REPO/config/r36s.conf"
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

# a program that ends before the first picture has run: once, and it is not a failure; an emulator that is not there is one
conf "$T/c" 'echo once>>ONCE.TXT' > "$T/once.conf"
rc=0; "$T/cli" "$CORE" "$T/once.conf" "$T" 5 > "$T/once.log" 2>&1 || rc=$?
chk "a program that ends at once runs once, and that is no failure" "[ $rc = 0 ] && [ \"\$(grep -c once '$T/c/ONCE.TXT')\" = 1 ] && grep -q 'ended at once' '$T/once.log'"
rc=0; "$T/cli" "$T/nowhere.dylib" "$T/once.conf" "$T" 5 > "$T/none.log" 2>&1 || rc=$?
chk "an emulator that is not there is a failure" "[ $rc = 1 ] && grep -q 'could not be loaded' '$T/none.log'"

# a file keeps the date a DOS program sets on it, and COPY keeps it (core/file-date.patch)
mkdir "$T/dates"; python3 "$REPO/tests/dates/filedate.py" build "$T/dates"
conf "$T/dates" 'FILEDATE.COM
copy SET.TXT COPIED.TXT' > "$T/dates.conf"
rc=0; TZ=UTC "$T/cli" "$CORE" "$T/dates.conf" "$T" 15 > "$T/dates.log" 2>&1 || rc=$?
chk "a file keeps the date a DOS program sets on it" "[ $rc = 0 ] && python3 '$REPO/tests/dates/filedate.py' check '$T/dates' > '$T/dates.txt'"

# the recompiler, signed as the app is: it may only make code in the memory the entitlement allows
printf '%s' '<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>com.apple.security.cs.allow-jit</key><true/><key>com.apple.security.cs.disable-library-validation</key><true/></dict></plist>' > "$T/jit.plist"
codesign --force -s - --options runtime --entitlements "$T/jit.plist" "$T/cli" 2>/dev/null
rm -f "$T/c/HELLO.TXT"
conf "$T/c" 'echo hello>HELLO.TXT
pause' dynamic > "$T/jit.conf"
rc=0; "$T/cli" "$CORE" "$T/jit.conf" "$T" 5 > "$T/jit.log" 2>&1 || rc=$?
chk "the recompiler runs under the hardened runtime" "[ $rc = 0 ] && grep -q hello '$T/c/HELLO.TXT'"

# the app runs one program after another in the same process
rm -f "$T/c/HELLO.TXT"
conf "$T/c" 'echo second>SECOND.TXT
pause' dynamic > "$T/second.conf"
rc=0; "$T/cli" "$CORE" "$T/jit.conf" "$T" 4 "$T/second.conf" > "$T/two.log" 2>&1 || rc=$?
chk "a second program runs after the first, in the same process" "[ $rc = 0 ] && grep -q hello '$T/c/HELLO.TXT' && grep -q second '$T/c/SECOND.TXT'"

# the mouse: MOUSE.COM sets mode 12h (640x480), waits six seconds and writes where the pointer is and how far it moved
printf '\270\022\000\315\020\061\300\315\063\264\000\315\032\211\326\264\000\315\032\051\362\201\372\156\000\162\364' > "$T/c/MOUSE.COM"
printf '\270\003\000\315\063\211\016\200\002\211\026\202\002\270\013\000\315\063\211\016\204\002\211\026\206\002' >> "$T/c/MOUSE.COM"
printf '\264\074\061\311\272\114\001\315\041\211\303\264\100\271\010\000\272\200\002\315\041\315\040M.BIN\000' >> "$T/c/MOUSE.COM"
conf "$T/c" 'MOUSE.COM' > "$T/mouse.conf"
# x, y, mickeys across, mickeys down
mouse() { rm -f "$T/c/M.BIN"; env "$1=1" "$T/cli" "$CORE" "$T/mouse.conf" "$T" 15 > "$T/mouse.log" 2>&1 || true; od -An -td2 "$T/c/M.BIN" 2>/dev/null; }
at=$(mouse MM_TEST_AT)
chk "the Mac's mouse: the pointer goes to the place given, a quarter across and three down, with its motion" \
	"echo $at | awk '{ exit !(\$1 >= 157 && \$1 <= 161 && \$2 >= 357 && \$2 <= 361 && (\$3 || \$4)) }'"
drag=$(mouse MM_TEST_DRAG)
chk "a drag (iPad and iPhone) moves the pointer from the middle" "echo $drag | awk '{ exit !(\$1 > 320 && \$2 > 240) }'"

if [ -n "${IOCHECK_DIR:-}" ]; then
	cp -R "$IOCHECK_DIR" "$T/io"; rm -f "$T/io/IOCHECK.TXT"
	conf "$T/io" 'IOCHECK /A' > "$T/io.conf"
	"$T/cli" "$CORE" "$T/io.conf" "$T" 400 > "$T/io.log" 2>&1 || true
	chk "IO Checker's self-run finishes and writes its report" "grep -q '^all + speaker + LPT 16 ' '$T/io/IOCHECK.TXT'"
	cat "$T/io/IOCHECK.TXT" 2>/dev/null || true
	grep '^ran ' "$T/io.log" || tail -5 "$T/io.log"
fi
exit $failed
