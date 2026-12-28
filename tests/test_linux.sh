#!/bin/sh
# Runs the built host (scripts/build-linux.sh) headless in Docker: a DOS batch file writes a file to the mounted folder and the
# program ends by itself. Checks the version, the configuration being taken (8000 cycles, the recompiler) and the refusals.
# With IOCHECK_DIR=<folder holding IOCHECK.EXE> it also runs IO Checker's self-run (about 3 minutes). Says nothing about a real R36S.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$REPO/build/linux/mididos" ] || { echo "build first: scripts/build-linux.sh" >&2; exit 1; }
T="$REPO/build/test"; rm -rf "$T"; mkdir -p "$T/c"
fail=0; chk() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
conf() { cat "$REPO/config/r36s.conf"; printf '\n[autoexec]\n@echo off\nmount c "/t/%s"\nc:\n%b\nexit\n' "$1" "$2"; }
run() { docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout $1 /md/mididos --core /md/dosbox_pure_libretro.so $2" > "$T/log" 2>&1; }

run 10 --version
chk "--version names itself and the core's pin" "grep -q '^mididos $(cat "$REPO/VERSION") (DOSBox Pure ' '$T/log'"
conf c 'echo hello>> OUT.TXT' > "$T/t.conf"
rc=0; run 60 "--stats /t/stats --option dosbox_pure_perfstats=detailed /t/t.conf" || rc=$?
chk "a program that ends at once: it runs once (it used to run twice), and mididos ends cleanly" "[ $rc = 0 ] && [ \"\$(grep -c hello '$T/c/OUT.TXT')\" = 1 ] && grep -q 'ended at once' '$T/log'"
rc=0; run 10 /t/nope.conf || rc=$?
chk "--stats writes the report, the timeline and the underruns, even for a run that ended at once" "grep -q '^mididos run report' '$T/stats/run.txt' && grep -q '^WHAT TO TRY' '$T/stats/run.txt' && head -n 1 '$T/stats/timeline.tsv' | grep -q '^t_s' && [ -f '$T/stats/underruns.tsv' ]"
chk "a missing configuration is refused" "[ $rc = 2 ]"
rc=0; run 10 /t/c/OUT.TXT || rc=$?
chk "something that is not a .conf is refused" "[ $rc = 2 ] && grep -q usage '$T/log'"

# what the host tells DOS: a program sees the variables, and the same is written for a person
conf c 'set> ENV.TXT' > "$T/env.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_HOST_REPORT=/t/ANSIHOST.TXT mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/env.conf" > "$T/log" 2>&1 || rc=$?
chk "a DOS program is told what it runs on" "[ $rc = 0 ] && grep -q '^ANSIHOST=1' '$T/c/ENV.TXT' && grep -q '^AH_HOST=mididos $(cat "$REPO/VERSION")' '$T/c/ENV.TXT' && grep -q '^AH_CYCLES=8000' '$T/c/ENV.TXT' && grep -q '^AH_SOUND=gus,sb16,opl,speaker,lpt' '$T/c/ENV.TXT' && grep -q '^AH_LFN=1' '$T/c/ENV.TXT' && grep -q '^AH_SOUNDIN=0' '$T/c/ENV.TXT'"
chk "and the same is in ANSIHOST.TXT" "grep -qx 'ansihost=1' '$T/ANSIHOST.TXT' && grep -qx 'cycles=8000' '$T/ANSIHOST.TXT'"

# MIDI: a DOS program writes a note to the MPU-401 and the host sends it on (to a file here, in place of a USB device)
mkdir -p "$T/midi"
# NOTE.COM: UART mode (3Fh to port 331h), then note on and note off to port 330h
printf '\272\061\003\260\077\356\272\060\003\260\220\356\260\074\356\260\144\356\260\200\356\260\074\356\260\100\356\315\040' > "$T/midi/NOTE.COM"
conf midi 'NOTE.COM\nset> ENV.TXT' > "$T/midi.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_FILE=/t/midi.bin mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/midi.conf" > "$T/log" 2>&1 || rc=$?
chk "a note a DOS program plays on the MPU-401 reaches the MIDI output" "[ $rc = 0 ] && od -An -v -tx1 '$T/midi.bin' | tr -d ' \n' | grep -q 903c64803c40"
chk "and the program is told there is MIDI" "grep -q '^AH_SOUND=.*,midi' '$T/midi/ENV.TXT'"

# the built-in synthesizer: with no device, NOTEON.COM holds a note for a second (INT 15h AH=86h) and the synthesizer plays it
mkdir -p "$T/synth"
printf '\272\061\003\260\077\356\272\060\003\260\220\356\260\074\356\260\144\356\264\206\271\017\000\272\100\102\315\025\272\060\003\260\200\356\260\074\356\260\100\356\315\040' > "$T/synth/NOTEON.COM"
conf synth 'NOTEON.COM\nset> ENV.TXT' > "$T/synth.conf"
rc=0; run 60 /t/synth.conf || rc=$?
if grep -q 'built-in synthesizer: plays' "$T/log"; then
  chk "the built-in synthesizer takes the note when no device is there, and it sounds" "[ $rc = 0 ] && grep -q 'built-in synthesizer: [0-9]* MIDI bytes, loudest [1-9]' '$T/log'"
  chk "the limiter after it cuts nothing off" "grep -q 'limiter: .* 0 samples cut off' '$T/log'"
  chk "and the program is told there is MIDI to play, but no MIDI input" "grep -q '^AH_SOUND=.*,midi' '$T/synth/ENV.TXT' && grep -q '^AH_MIDIIN=0' '$T/synth/ENV.TXT'"
  chk "its sound bank, FluidR3 GM, is found beside the core and read" "grep -q 'sound bank FluidR3_GM.sf2: in after' '$T/log' && grep -q 'sound bank in\$' '$T/log'"
  rc=0; run 60 "--soundfont /t/nowhere.sf2 /t/synth.conf" || rc=$?
  chk "a bank that cannot be read is said, and the synthesizer's own instruments play" "[ $rc = 0 ] && grep -q 'could not be read' '$T/log' && grep -q 'loudest [1-9]' '$T/log'"
  rc=0; run 60 "--soundfont none /t/synth.conf" || rc=$?
  chk "--soundfont none reads no bank" "[ $rc = 0 ] && ! grep -q 'sound bank FluidR3' '$T/log' && grep -q 'sound bank none' '$T/log'"
  rc=0; run 60 "--synth none /t/synth.conf" || rc=$?
  chk "--synth none: no synthesizer, and no MIDI said" "[ $rc = 0 ] && ! grep -q 'built-in synthesizer' '$T/log' && ! grep -q '^AH_SOUND=.*,midi' '$T/synth/ENV.TXT'"
else
  echo "skip the built-in synthesizer: not in this build (SYNTH=0)"
fi

# MIDI in: notes that arrive (through a pipe here, in place of a USB keyboard) interrupt a DOS program, which writes them down
mkdir -p "$T/midiin"
python3 "$REPO/tests/midi/midiin.py" "$T/midiin"
conf midiin MIDIIN.COM > "$T/midiin.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_IN_FILE=/tmp/keys mididos-build \
  sh -c "mkfifo /tmp/keys; (sleep 8; printf '\\220\\074\\144' > /tmp/keys) & SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --stats /t/stats-in --core /md/dosbox_pure_libretro.so /t/midiin.conf" > "$T/log" 2>&1 || rc=$?
chk "a note played into the MIDI input reaches a DOS program" "[ $rc = 0 ] && od -An -v -tx1 '$T/midiin/MIDIIN.BIN' | tr -d ' \n' | grep -q 903c64"
chk "the report counts the MIDI bytes that came in, and the timeline has rows and the REP count" "grep -q '^  in: 3 bytes' '$T/stats-in/run.txt' && [ \$(wc -l < '$T/stats-in/timeline.tsv') -gt 3 ] && grep -q 'repeated string elements charged' '$T/stats-in/run.txt'"

# the Sound Blaster's MIDI UART mode (DSP 35h): bytes written to the DSP reach MIDI out, and MIDI that arrives is read from the DSP by its
# interrupt; the program echoes three bytes it reads (SBUART.COM, tests/midi/sbuart.py)
mkdir -p "$T/sbuart"; python3 "$REPO/tests/midi/sbuart.py" "$T/sbuart"
conf sbuart SBUART.COM > "$T/sbuart.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_FILE=/t/sbuart.bin -e MIDIDOS_MIDI_IN_FILE=/tmp/keys mididos-build \
  sh -c "mkfifo /tmp/keys; (sleep 8; printf '\\221\\100\\120') > /tmp/keys & SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/sbuart.conf" > "$T/log" 2>&1 || rc=$?
chk "the Sound Blaster's MIDI UART mode: bytes written to the DSP reach MIDI out, and MIDI in is read from it" "[ $rc = 0 ] && od -An -v -tx1 '$T/sbuart.bin' | tr -d ' \n' | grep -q '^903c64914050'"

# the MPU-401's intelligent mode, EXCLUSIVE TO HOST : ON (97h): a SysEx message that arrives through MIDI in reaches the program as the mark FFh then the
# message (MPUSYX.COM, tests/midi/mpusysex.py; Roland's MPU-401 Technical Reference Manual, 4.3 and 5.2)
mkdir -p "$T/mpusyx"; python3 "$REPO/tests/midi/mpusysex.py" "$T/mpusyx"
conf mpusyx MPUSYX.COM > "$T/mpusyx.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_IN_FILE=/tmp/keys mididos-build \
  sh -c "mkfifo /tmp/keys; (sleep 6; printf '\\360\\101\\020\\026\\022\\001\\002\\367') > /tmp/keys & SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/mpusyx.conf" > "$T/log" 2>&1 || rc=$?
chk "intelligent mode, command 97h: a SysEx message from MIDI in reaches the program after the MPU-401's mark" "[ $rc = 0 ] && od -An -v -tx1 '$T/mpusyx/MPUSYX.BIN' | tr -d ' \n' | grep -q '^fff0411016120102f7'"

# the MPU-401's intelligent mode, playing: the mark that ends a track (FCh) is not sent out as a MIDI Stop; the only one is the program's own, by command 05h
# (MPUEND.COM, tests/midi/mpuend.py; the same manual, "DATA END")
mkdir -p "$T/mpuend"; python3 "$REPO/tests/midi/mpuend.py" "$T/mpuend"
conf mpuend MPUEND.COM > "$T/mpuend.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_FILE=/t/mpuend.bin mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 30 /md/mididos --core /md/dosbox_pure_libretro.so /t/mpuend.conf" > "$T/log" 2>&1 || rc=$?
chk "intelligent mode: a track's end mark is not sent out as a MIDI Stop" "[ $rc = 0 ] && od -An -v -tx1 '$T/mpuend.bin' | tr -d ' \n' | grep -q 'fa903c64fcb07b00' && [ \"\$(od -An -v -tx1 '$T/mpuend.bin' | tr ' ' '\n' | grep -c fc)\" = 1 ]"

# and recording (MPUREC.COM, tests/midi/mpurec.py; core/mpu_record.h): two messages half a second apart arrive with the time before each, 200 ticks a second here,
# and STOP RECORD gives the mark FCh; MIDI IN goes on to MIDI OUT
mkdir -p "$T/mpurec"; python3 "$REPO/tests/midi/mpurec.py" "$T/mpurec"
conf mpurec MPUREC.COM > "$T/mpurec.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MIDI_FILE=/t/mpurec.out -e MIDIDOS_MIDI_IN_FILE=/tmp/keys mididos-build \
  sh -c "mkfifo /tmp/keys; (sleep 6; printf '\\220\\074\\144'; sleep 0.5; printf '\\200\\074\\100') > /tmp/keys & SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/mpurec.conf" > "$T/log" 2>&1 || rc=$?
hex() { od -An -v -tx1 "$1" | tr -d ' \n'; }
chk "intelligent mode records: each message with its time, the end with its mark, and MIDI IN goes on to MIDI OUT" \
  "[ $rc = 0 ] && hex '$T/mpurec/MPUREC.BIN' | grep -Eq '^..903c64(5[0-9a-f]|6[0-9a-f]|7[0-9a-f])803c40fe..fc\$' && hex '$T/mpurec.out' | grep -q '903c64803c40'"

# the pad alone: the on-screen keyboard types at the prompt, and a running program gets its own keymap (screenshots in build/test/shots)
mkdir -p "$T/typed" "$T/keys" "$T/km" "$T/shots"
python3 "$REPO/tests/pad-scripts.py" type > "$T/type.txt"; python3 "$REPO/tests/pad-scripts.py" keymap > "$T/keymap.txt"
padrun() { docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_PAD_SCRIPT="/t/$1" -e MIDIDOS_KEYMAPS=/t/km \
  -e MIDIDOS_ROOTS=/t -e MIDIDOS_SHOT_DIR=/t/shots mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 90 /md/mididos --core /md/dosbox_pure_libretro.so $2" > "$T/log" 2>&1; }
{ cat "$REPO/config/r36s.conf"; printf '\n[autoexec]\nmount c "/t/typed"\nc:\n'; } > "$T/typed.conf"
rc=0; padrun type.txt /t/typed.conf || rc=$?
chk "the on-screen keyboard types at the prompt: MD A made the folder" "[ -n \"\$(find '$T/typed' -maxdepth 1 -iname a -type d)\" ]"
chk "Select and Start held leave" "[ $rc = 0 ] && grep -q 'Select and Start held' '$T/log'"
# WAITKEY.COM: reads keys until Esc, then ends
printf '\264\010\315\041\074\033\165\370\315\040' > "$T/keys/WAITKEY.COM"
conf keys WAITKEY.COM > "$T/keys.conf"
rc=0; padrun keymap.txt /t/keys.conf || rc=$?
chk "the pad sees which program runs, by its path" "grep -qi 'pad: now in /keys/WAITKEY.COM' '$T/log'"
chk "a key chosen on the Keymap page is saved for that program" "grep -qi '^program = /keys/WAITKEY.COM' '$T'/km/*.TXT && grep -qx 'up = 1' '$T'/km/*.TXT"
chk "B is Esc again once the menu is closed: the program ends, and so does mididos" "[ $rc = 0 ]"
# KEY1.COM: writes the first character it reads to KEY.TXT, then ends
mkdir -p "$T/bracket"; python3 "$REPO/tests/pad-scripts.py" bracket > "$T/bracket.txt"
printf '\264\010\315\041\242\045\001\264\074\061\311\272\046\001\315\041\211\303\264\100\271\001\000\272\045\001\315\041\264\076\315\041\270\000\114\315\041\000KEY.TXT\000' > "$T/bracket/KEY1.COM"
conf bracket KEY1.COM > "$T/bracket.conf"
rc=0; padrun bracket.txt /t/bracket.conf || rc=$?
chk "L1 and R2 together send ] (and neither Alt nor Ctrl gets in the way)" "[ $rc = 0 ] && [ \"\$(cat '$T/bracket/KEY.TXT' 2>/dev/null)\" = ']' ]"

# the system's notices over the picture: what was in the file at the start is history; an info notice, then an error that stays
# until a button, which is used up (the program gets the next one: Backspace, not Enter); the log's times are there
mkdir -p "$T/notice"; python3 "$REPO/tests/pad-scripts.py" notice > "$T/notice.txt"
printf '100\tinfo\tHeadphones in\n' > "$T/events"
printf '\264\010\315\041\242\045\001\264\074\061\311\272\046\001\315\041\211\303\264\100\271\001\000\272\045\001\315\041\264\076\315\041\270\000\114\315\041\000KEY.TXT\000' > "$T/notice/KEY1.COM"
conf notice KEY1.COM > "$T/notice.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_PAD_SCRIPT=/t/notice.txt -e MIDIDOS_TOASTS=/t/events \
  -e MIDIDOS_ROOTS=/t -e MIDIDOS_SHOT_DIR=/t/shots mididos-build \
  sh -c "(sleep 8; printf '200\tinfo\tUSB headset\n' >> /t/events; sleep 1; printf '201\terror\tData card removed\n' >> /t/events) & SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/notice.conf" > "$T/log" 2>&1 || rc=$?
chk "the log has times: the window, the core, the program and the picture" "grep -q '^mididos: window open at [0-9.]* s' '$T/log' && grep -q '^mididos: core opened at [0-9.]* s' '$T/log' && grep -q '^mididos: program loaded at [0-9.]* s' '$T/log' && grep -q '^mididos: picture [0-9x]* at [0-9.]* s' '$T/log' && grep -q '^core: [0-9.]* s \[DOSBOX' '$T/log'"
chk "a notice from the system's file is shown, the history in it is not" "grep -q 'notice (info): USB headset' '$T/log' && ! grep -q 'Headphones in' '$T/log'"
chk "an error is shown after it, and a button dismisses it" "grep -q 'notice (error): Data card removed' '$T/log' && grep -q 'notice dismissed' '$T/log'"
chk "and that button is used up: the program's next key is Backspace" "[ $rc = 0 ] && [ \"\$(od -An -tx1 '$T/notice/KEY.TXT' | tr -d ' \n')\" = 08 ]"

# the window is not black before the program's first picture: a screenshot at the first look shows the name and the seconds
mkdir -p "$T/splash"; cp "$T/notice/KEY1.COM" "$T/splash/"; printf '0 shot 9 0\n' > "$T/splash.txt"
conf splash KEY1.COM > "$T/splash.conf"
rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_PAD_SCRIPT=/t/splash.txt -e MIDIDOS_SHOT_DIR=/t/shots -e MIDIDOS_TOASTS=/nonexistent mididos-build \
  sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 8 /md/mididos --core /md/dosbox_pure_libretro.so /t/splash.conf" > "$T/log" 2>&1 || rc=$?
chk "before the first picture the window shows MIDIDOS and the seconds, not black" "python3 -c \"
d=open('$T/shots/shot-9.bmp','rb').read(); import struct; off=struct.unpack('<I',d[10:14])[0]; px=d[off:]
lit=sum(1 for i in range(0,len(px),4) if px[i]|px[i+1]|px[i+2]); import sys; sys.exit(0 if lit>2000 and lit<len(px)//8 else 1)\""

# long file names: a DOS program makes, finds, renames and deletes them (answers as DOSBox-X gives them)
mkdir -p "$T/long"
python3 "$REPO/tests/lfn/lfntest.py" build "$T/long"
conf long LFNTEST.COM > "$T/long.conf"
rc=0; run 60 /t/long.conf || rc=$?
python3 "$REPO/tests/lfn/lfntest.py" check "$T/long" > "$T/lfn.log" 2>&1 || rc=1
chk "long file names: every call answered right, and the host folder is left as it should be" "[ $rc = 0 ] && grep -q ', 0 wrong' '$T/lfn.log'"

# a file's date set by a DOS program stays on the file in the mounted folder, and COPY keeps it (core/file-date.patch; the container's clock is in UTC)
mkdir -p "$T/dates"; python3 "$REPO/tests/dates/filedate.py" build "$T/dates"
conf dates 'FILEDATE.COM\ncopy SET.TXT COPIED.TXT' > "$T/dates.conf"
rc=0; run 60 /t/dates.conf || rc=$?
python3 "$REPO/tests/dates/filedate.py" check "$T/dates" > "$T/dates.log" 2>&1 || rc=1
chk "a file keeps the date a DOS program sets on it" "[ $rc = 0 ]"

# the cell screen (INT 2Fh): 80 by 30 on a computer, 64 by 24 on an R36S; the pixels are compared with the font's own glyphs
printf 'GameConsole R36S\n' > "$T/model"
for size in "80 30 /nowhere" "64 24 /t/model"; do
  set -- $size; d=cells$1; mkdir -p "$T/$d"
  python3 "$REPO/tests/cells/cells.py" build "$T/$d"
  conf $d 'CELLS.COM\nset> ENV.TXT' > "$T/$d.conf"
  rc=0; docker run --rm --platform linux/arm64 -v "$REPO/build/linux":/md:ro -v "$T":/t -e MIDIDOS_MODEL_FILE=$3 mididos-build \
    sh -c "SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 /md/mididos --core /md/dosbox_pure_libretro.so /t/$d.conf" > "$T/log" 2>&1 || rc=$?
  python3 "$REPO/tests/cells/cells.py" check "$T/$d" $1 $2 > "$T/$d.log" 2>&1 || rc=1
  chk "the cell screen at $1 by $2: drawn from the font, and what is wrong is refused" "[ $rc = 0 ]"
  chk "and the program is told it" "grep -q '^AH_CELLS=$1x$2' '$T/$d/ENV.TXT'"
done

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
