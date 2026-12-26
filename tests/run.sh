#!/bin/sh
# Builds the engine and runs our own DOS test programs in it. Needs nasm.
set -eu
cd "$(dirname "$0")/.."
# within SECONDS COMMAND...: ends one that hangs, and says where it was (build/host/run has a limit of its own, -t)
within() {
	most=$1; shift; "$@" & it=$!; began=$(date +%s)
	while kill -0 $it 2>/dev/null; do
		if [ $(($(date +%s) - began)) -ge "$most" ]; then
			echo "FAIL $1: not done after $most s"; sample $it 1 2>/dev/null | sed -n '/Call graph/,/Total number/p' | head -40 || true
			kill -9 $it; wait $it 2>/dev/null || true; return 124
		fi
		sleep 0.1
	done
	wait $it
}
sh scripts/fetch-parts.sh; sh scripts/check-licences.sh; python3 -I scripts/compat-list.py --check; python3 -I scripts/draw-icon.py --check & icon=$!; make -s -j4; wait $icon
sh scripts/take-shipped.sh; sh scripts/licences.sh > build/LICENCES.txt; [ "$(grep -c '^====' build/LICENCES.txt)" -ge 10 ]
[ "$(grep -c '^# ' app/PRIVACY.txt)" -ge 8 ] && ! grep -n '\[\[' app/PRIVACY.txt || { echo "FAIL the privacy policy: not whole, or with a gap in it"; exit 1; }
T=build/test; rm -rf $T; mkdir -p $T/c $T/d "$T/c/A long folder name"
nasm -f bin tests/programs/basics.asm -o $T/c/BASICS.COM
build/host/run -t 20 -d $T/d -p $T/basics.ppm $T/c 'C:\BASICS.COM' || { echo "FAIL basics: check $?"; exit 1; }
[ "$(cat $T/d/TEST.TXT)" = hello ] || { echo "FAIL the file on D:"; exit 1; }
echo "PASS basics"
nasm -f bin tests/programs/video.asm -o $T/c/VIDEO.COM; nasm -f bin tests/programs/packed.asm -o $T/c/PACKED.EXE
build/host/run -t 10 -p $T/video.ppm $T/c 'C:\VIDEO.COM' || { echo "FAIL video: check $?"; exit 1; }
[ "$(head -c 15 $T/video.ppm | tr '\n' ' ')" = "P6 800 600 255 " ] && [ "$(tail -c +2416 $T/video.ppm | head -c 2400 | tr -d '\377' | wc -c | tr -d ' ')" = 0 ] || { echo "FAIL video: the picture"; exit 1; }
build/host/run -t 10 $T/c 'C:\PACKED.EXE' || { echo "FAIL packed: not 600,000 bytes free"; exit 1; }
nasm -f bin -DPKLITE tests/programs/packed.asm -o $T/c/PACKED2.EXE; build/host/run -t 10 $T/c 'C:\PACKED2.EXE' || { echo "FAIL packed: PKLITE loaded too low"; exit 1; }
echo "PASS video, letters and memory"
nasm -f bin tests/programs/novesa.asm -o $T/c/NOVESA.COM
build/host/run -t 10 -n $T/c 'C:\NOVESA.COM' || { echo "FAIL no VESA: check $?"; exit 1; }
code=0; build/host/run -t 10 $T/c 'C:\NOVESA.COM' || code=$?; [ $code = 1 ] || { echo "FAIL no VESA: $code without -n, not 1"; exit 1; }
echo "PASS a plain VGA without VESA, when asked for"
nasm -f bin tests/programs/oldgames.asm -o $T/c/OLDGAMES.COM
build/host/run -t 10 $T/c 'C:\OLDGAMES.COM' || { echo "FAIL old games: check $?"; exit 1; }
echo "PASS padded names, the VESA list, CGA palettes and a program's own letters"
nasm -f bin tests/programs/calls.asm -o $T/c/CALLS.COM
build/host/run -t 5 -s 1 -k "1E 38+1E" $T/c 'C:\CALLS.COM' || { echo "FAIL calls: check $?"; exit 1; }
echo "PASS a folder's name is no file, F1h, the device drivers, a key after the keyboard is emptied, which Alt is down"
nasm -f bin tests/programs/music.asm -o $T/c/MUSIC.COM; nasm -f bin tests/programs/block.asm -o $T/c/BLOCK.EXE
build/host/run -t 10 -p $T/music.ppm $T/c 'C:\MUSIC.COM' || { echo "FAIL music programs: check $?"; exit 1; }
[ "$(head -c 15 $T/music.ppm | tr '\n' ' ')" = "P6 720 480 255 " ] || { echo "FAIL music programs: a text screen of 480 lines is not shown whole"; exit 1; }
build/host/run -t 10 $T/c 'C:\BLOCK.EXE' || { echo "FAIL the last block of an EXE"; exit 1; }
echo "PASS the setup's memory, the UltraSound's copies both ways and in time, a tall text screen, an EXE's last block"
nasm -f bin tests/programs/vgacard.asm -o $T/c/VGACARD.COM
build/host/run -t 10 $T/c 'C:\VGACARD.COM' || { echo "FAIL VGA and disk: check $?"; exit 1; }
echo "PASS the VGA's ROM and state, the pause after a line, a copy by the latches, a disk's parameters"
nasm -f bin tests/programs/clock.asm -o $T/c/CLOCK.COM
build/host/run -t 20 $T/c 'C:\CLOCK.COM' || { echo "FAIL clock: check $?"; exit 1; }
echo "PASS a clock of ticks and count that never goes back, and no tick lost in long copies"
nasm -f bin tests/programs/tempo.asm -o $T/c/TEMPO.COM
tempo() { for try in 1 2 3; do build/host/run -t 10 $1 $T/c 'C:\TEMPO.COM' $2 >/dev/null 2>&1 && return; done; echo "FAIL tempo: a timer set anew at each tick loses time ($*)"; exit 1; }     # three times, for a busy computer
tempo "" H; tempo "-x 25" W
echo "PASS the tempo of a player that sets the timer anew at each tick"
nasm -f bin tests/programs/sectors.asm -o $T/c/SECTORS.COM
build/host/run -t 10 $T/c 'C:\SECTORS.COM' || { echo "FAIL sectors: INT 25h or 26h"; exit 1; }
echo "PASS sectors"
nasm -f bin tests/programs/mouse.asm -o $T/c/MOUSE.COM
build/host/run -t 10 $T/c 'C:\MOUSE.COM' || { echo "FAIL mouse: the pointer's place"; exit 1; }
echo "PASS mouse"
nasm -f bin tests/programs/keys.asm -o $T/c/KEYS.COM
build/host/run -t 10 -s 0.5 -k "1E 30 1C" $T/c 'C:\KEYS.COM' || { echo "FAIL keys"; exit 1; }
nasm -f bin tests/programs/idle.asm -o $T/c/IDLE.COM
slow=; if command -v taskpolicy >/dev/null; then slow="taskpolicy -c background"; fi
rests() { $slow build/host/run -t 20 $T/c 'C:\IDLE.COM' ${1:-} 2>&1 | sed -n 's/.* waited \([0-9]*\)\..* s in \([0-9]*\) rests.*/\1 \2/p'; }
set -- $(rests) $(rests W); [ "${1:-0}" -ge 3 ] && [ "${4:-9}" -le 2 ] || { echo "FAIL a program that waits for a key rests $1 s of 5, one that works $4 times"; exit 1; }
echo "PASS rests while a program only asks for a key ($1 s of 5), and not while it works"
nasm -f bin -DMOVED tests/programs/keys.asm -o $T/c/KEYS2.COM
build/host/run -t 10 -s 0.5 -k "1E 30 1C" $T/c 'C:\KEYS2.COM' || { echo "FAIL keys with the hardware interrupts moved, as by a DOS extender"; exit 1; }
echo "PASS keys"
nasm -f bin tests/programs/divide.asm -o $T/c/DIVIDE.COM
build/host/run -t 10 $T/c 'C:\DIVIDE.COM' || { echo "FAIL divide"; exit 1; }
echo "PASS divide"
nasm -f bin tests/programs/parent.asm -o $T/c/PARENT.COM
build/host/run -t 10 $T/c 'C:\PARENT.COM' || { echo "FAIL parent"; exit 1; }
echo "PASS parent"
nasm -f bin tests/programs/debugger.asm -o $T/c/DEBUGGER.COM; printf 'DEBUGGER\r\nif errorlevel 1 md BAD1\r\nDEBUGGER\r\nif errorlevel 1 md BAD2\r\nmd DONE\r\n' > $T/c/G.BAT
build/host/run -t 10 $T/c 'C:\G.BAT' > /dev/null 2>&1 || true
[ -d $T/c/DONE ] && [ ! -e $T/c/BAD1 ] && [ ! -e $T/c/BAD2 ] || { echo "FAIL debugger"; ls $T/c; exit 1; }
echo "PASS debugger"
nasm -f bin tests/programs/lfn.asm -o $T/c/LFN.COM; rm -rf "$T/c/A new folder"
build/host/run -t 10 $T/c 'C:\LFN.COM' || { echo "FAIL long names: check $?"; exit 1; }
echo "PASS long file names"
N=$T/names; mkdir -p $N/SUB; printf 1 > "$N/Cafè x.mid"; printf 2 > "$N/Café x.mid"; printf 3 > "$N/$(printf 'Zoe\314\210').mid"; printf 4 > "$N/日本.txt"; printf 5 > "$N/SUB/a è.txt"; printf 6 > "$N/SUB/a é.txt"
nasm -f bin tests/programs/names.asm -o $N/NAMES.COM
build/host/run -t 10 $N 'C:\NAMES.COM' || { echo "FAIL names with accents: check $?"; exit 1; }
[ "$(cat "$N/Niño.mid" "$N/Süb 2/a é.txt" "$N/日本.txt")" = 264 ] && [ -f "$N/Crème Été.text" ] && [ ! -e "$N/Cafè x.mid" ] && [ ! -e "$N/Süb 2/a è.txt" ] || { echo "FAIL names with accents: the files"; ls -R $N; exit 1; }
echo "PASS names with accents, and short names that stay"
N=$T/names83; mkdir -p "$N/ñandú"; nasm -f bin tests/programs/names83.asm -o "$N/Übér.com"; printf 7 > "$N/$(printf 'de\314\201ja\314\200').txt"
build/host/run -t 10 $N 'C:\übér.com' 'déjà.txt' || { echo "FAIL 8.3 names with accents: check $?"; exit 1; }
[ -f "$N/ÅS.TXT" ] && [ ! -e "$N/MÜS.TXT" ] || { echo "FAIL 8.3 names with accents: the files"; ls $N; exit 1; }
printf 'dir > OUT.TXT\r\ncopy *.txt d:\\\r\n' > $N/D.BAT; build/host/run -t 10 -d $T/d $N 'C:\D.BAT' > /dev/null 2>&1 || true
iconv -f CP437 -t UTF-8 $N/OUT.TXT | grep -q '^DÉJà.*déjà.txt' && [ -f "$T/d/ÅS.TXT" ] && [ "$(cat "$T/d/DÉJà.TXT")" = 7 ] || { echo "FAIL 8.3 names with accents in COMMAND.COM"; ls $T/d; iconv -f CP437 -t UTF-8 $N/OUT.TXT; exit 1; }
echo "PASS 8.3 names with accents"
nasm -f bin tests/programs/ems.asm -o $T/c/EMS.COM
build/host/run -t 10 $T/c 'C:\EMS.COM' || { echo "FAIL expanded memory: check $?"; exit 1; }
echo "PASS expanded memory"
nasm -f bin tests/programs/crash.asm -o $T/c/CRASH.COM; code=0
build/host/run -t 10 $T/c 'C:\CRASH.COM' || code=$?; [ $code = 255 ] || { echo "FAIL crash: $code, not 255"; exit 1; }
nasm -f bin tests/programs/paging.asm -o $T/c/PAGING.COM
for a in "" t; do code=0; build/host/run -t 10 $T/c 'C:\PAGING.COM' $a || code=$?; [ $code = 255 ] || { echo "FAIL paging $a: $code, not 255"; exit 1; }; done
echo "PASS a fault ends the machine and not the app"
mkdir -p $T/fcb/FOLDER; for i in 1 2 3 4 5; do echo $i > $T/fcb/N$i.TMP; done; nasm -f bin tests/programs/fcb.asm -o $T/fcb/FCB.COM
build/host/run -t 10 -d $T/d $T/fcb 'C:\FCB.COM' 'one.txt d:*.dat' || { echo "FAIL control blocks: check $?"; exit 1; }
printf 'aaaaaaaaaaaaaaaabbbbbbbbbbbbbbbbcccccccc' | cmp -s - $T/fcb/ONE.TXT && [ "$(ls $T/fcb | tr '\n' ' ')" = "FCB.COM FOLDER ONE.TXT " ] || { echo "FAIL control blocks: the files"; ls $T/fcb; exit 1; }
rm $T/fcb/ONE.TXT; for i in 1 2 3 4 5; do echo $i > $T/fcb/N$i.TMP; done; printf 'FCB one.txt d:*.dat\r\nif errorlevel 1 md BAD\r\n' > $T/fcb/F.BAT
build/host/run -t 10 -d $T/d $T/fcb 'C:\F.BAT' > /dev/null 2>&1 || true
[ -f $T/fcb/ONE.TXT ] && [ ! -e $T/fcb/BAD ] || { echo "FAIL control blocks from COMMAND.COM"; exit 1; }
echo "PASS files by control block"
mkdir -p $T/bat; cp tests/batch/*.BAT $T/bat/; printf '\270\007\114\315\041' > $T/bat/CODE.COM          # ends with 7
build/host/run -t 10 $T/bat 'C:\T.BAT' "one two" >/dev/null 2>&1 || true
tr -d '\r' < $T/bat/OUT.TXT | cmp -s - tests/batch/EXPECTED.TXT || { echo "FAIL batch"; cat $T/bat/OUT.TXT; exit 1; }
nasm -f bin tests/programs/read.asm -o $T/bat/READ.COM; cp $T/bat/READ.COM $T/bat/MKDIR.COM
build/host/run -t 10 $T/bat 'C:\MORE.BAT' "one" >/dev/null 2>&1 || true
tr -d '\r' < $T/bat/OUT2.TXT | cmp -s - tests/batch/EXPECT2.TXT && [ ! -e $T/bat/NEVER.TXT ] || { echo "FAIL batch: pipes, input files, FOR"; cat $T/bat/OUT2.TXT; exit 1; }
echo "PASS batch files and COMMAND.COM"
nasm -f bin tests/programs/midi.asm -o $T/c/MIDI.COM
build/host/run -t 10 -m own -o $T/midi.txt -w $T/midi.raw $T/c 'C:\MIDI.COM' || { echo "FAIL midi"; exit 1; }
# the chord is heard and not at full scale
od -An -v -t d2 $T/midi.raw | awk '{for (i=1;i<=NF;i++) {x=$i<0?-$i:$i; if (x>m) m=x}} END {exit !(m>1000 && m<32000)}' || { echo "FAIL midi: the level"; exit 1; }
[ "$(head -9 $T/midi.txt | tr '\n' ',')" = "C0 00,90 3C 64,F8,90 40 64,F8,F0 7E 7F F7,F1 05,E0 00 40,B0 40 00," ] || { echo "FAIL midi: the messages"; cat $T/midi.txt; exit 1; }
[ "$(tail -1 $T/midi.txt)" = "BF 78 00" ] || { echo "FAIL midi: notes are left sounding"; exit 1; }
echo "PASS midi"
make -s build/host/sanitizer
if within 20 build/host/sanitizer; then make -s build/host/unpack_test
else echo "NOTE the address sanitizer does not work on this computer: the damaged archives go without it"; rm -f build/host/unpack_test; make -s build/host/unpack_test SANITIZE=undefined; fi
within 120 build/host/unpack_test 150 $(ls tests/archives/* | grep -v LOCK) || exit 1
echo "PASS archives of the DOS days, whole and damaged"
# MIDIDOS_ARCHIVES: a folder of real ones, only read
if [ -n "${MIDIDOS_ARCHIVES:-}" ]; then find "$MIDIDOS_ARCHIVES" -type f \( -iname '*.zip' -o -iname '*.lzh' -o -iname '*.arj' -o -iname '*.arc' -o -iname '*.zoo' \) -print0 | xargs -0 build/host/unpack_test 0 || exit 1; fi
make -s build/host/midi_time_test; within 120 build/host/midi_time_test || exit 1
echo "PASS notes in time, however late the sound is asked for"
make -s build/host/fm_time_test; within 120 build/host/fm_time_test || exit 1
echo "PASS FM notes in time, none lost, and the timers at once"
rm -rf $T/reports; mkdir -p $T/reports; python3 -I tests/baselines_test.py $T/reports > $T/baselines.log || { grep -v PASS $T/baselines.log; exit 1; }
echo "PASS baselines from the reports of several devices ($(grep -c PASS $T/baselines.log) checks)"
make -s build/host/speaker_test; within 120 build/host/speaker_test || exit 1
nasm -f bin tests/programs/speaker.asm -o $T/c/SPEAKER.COM; build/host/run -t 10 -w $T/speaker.raw $T/c 'C:\SPEAKER.COM' || { echo "FAIL speaker"; exit 1; }
python3 -I tests/speaker.py $T/speaker.raw || exit 1
echo "PASS speaker"
nasm -f bin tests/programs/midi2.asm -o $T/c/MIDI2.COM
build/host/run -t 10 -o $T/midi2.txt -i "1.5 F0 7E 01 F7 90 3C 64" -i "3 F0 7E 01 F7 90 3C 64" $T/c 'C:\MIDI2.COM' || { echo "FAIL midi2: check $?"; exit 1; }
[ "$(grep -v '^B' $T/midi2.txt | tr '\n' ',')" = "C1 05,FA,91 3C 64,91 3C 00,91 40 5A,91 40 00,90 3C 64,C5 07,95 40 41," ] || { echo "FAIL midi2: the messages"; cat $T/midi2.txt; exit 1; }
echo "PASS midi2 (intelligent mode, SysEx in, the Sound Blaster's port)"
nasm -f bin tests/programs/record.asm -o $T/c/RECORD.COM; python3 -I tests/record.py make $T/heard.raw
build/host/run -t 10 -r $T/heard.raw -d $T/d $T/c 'C:\RECORD.COM' || { echo "FAIL recording: check $?"; exit 1; }
python3 -I tests/record.py check $T/d || exit 1
build/host/run -t 10 -d $T/d $T/c 'C:\RECORD.COM' || { echo "FAIL recording with no microphone: check $?"; exit 1; }
[ "$(tr -d '\000' < $T/d/R16.RAW | wc -c | tr -d ' ')" = 0 ] || { echo "FAIL recording with no microphone: not silent"; exit 1; }
echo "PASS recording"
nasm -f bin tests/programs/bench.asm -o $T/BENCH.COM; python3 scripts/bench-com.py $T/BENCH.COM | cmp -s - engine/bench_com.h || { echo "FAIL bench: engine/bench_com.h is not tests/programs/bench.asm's"; exit 1; }
within 60 build/host/run bench $T > $T/bench.txt 2>/dev/null || { echo "FAIL bench"; exit 1; }
echo "PASS bench ($(cat $T/bench.txt))"
nasm -f bin tests/programs/parts.asm -o $T/PARTS.COM; python3 scripts/bench-com.py $T/PARTS.COM parts | cmp -s - engine/parts_com.h || { echo "FAIL bench: engine/parts_com.h is not tests/programs/parts.asm's"; exit 1; }
within 60 build/host/run parts $T > $T/parts.txt 2>/dev/null || { echo "FAIL the parts of the measurement"; cat $T/parts.txt; exit 1; }
echo "PASS the measurement in parts ($(grep ms $T/parts.txt | tr '\n' ' '))"
printf '\061\333\367\363\315\040' > $T/c/OVER.COM          # xor bx,bx; div bx; int 20h
make -s build/host/again; within 120 build/host/again $T/c $T/d 2>/dev/null || exit 1
echo "PASS 25 machines one after another"
if command -v swiftc >/dev/null 2>&1; then
	rm -rf $T/unpacked; mkdir -p $T/unpacked; python3 tests/make_zips.py $T/unpacked
	X=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}; S=$X/Toolchains/XcodeDefault.xctoolchain/usr/bin/swiftc
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library -import-objc-header engine/unpack.h app/Unpacker.swift app/Added.swift app/Verdict.swift app/Guess.swift app/Known.swift tests/install_test.swift build/host/unpack.o -o $T/unpacked-test
	set --; for z in build/Shipped/*.zip; do [ ! -f "$z" ] || set -- "$@" "$z"; done
	within 120 $T/unpacked-test tests/archives $T/unpacked "$@" > $T/unpacked.log || { grep FAIL $T/unpacked.log; exit 1; }
	echo "PASS archives onto C: ($(grep -c PASS $T/unpacked.log) checks)"
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library app/MIDIWire.swift tests/midi_wire_test.swift -o $T/wire-test
	within 60 $T/wire-test || exit 1
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library app/HardKeys.swift app/SoundBreak.swift tests/keys_test.swift -o $T/keys-test
	within 60 $T/keys-test > $T/keys.log || { grep FAIL $T/keys.log; exit 1; }
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library -D MIDIDOS_TESTING app/Trials.swift app/Statistics.swift tests/trials_test.swift -o $T/trials-test
	within 60 $T/trials-test > $T/trials.log || { grep FAIL $T/trials.log; exit 1; }
	echo "PASS the statistics, and the testing build's plan ($(grep -c PASS $T/trials.log) checks)"
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library app/Panels.swift tests/panels_test.swift -o $T/panels-test
	within 60 $T/panels-test > $T/panels.log || { grep FAIL $T/panels.log; exit 1; }
	echo "PASS the panels below the picture ($(grep -c PASS $T/panels.log) checks)"
	echo "PASS a connected keyboard's keys, and breaks in the sound ($(grep -c PASS $T/keys.log) checks)"
fi
