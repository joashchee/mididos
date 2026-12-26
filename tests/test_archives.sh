#!/bin/sh
# Tests the Apple app's unpacking (host/apple/Unpack, host/apple/App/Archive.swift) on this Mac: archives made by the DOS programs themselves,
# hostile zips, damaged files, and the DOS programs that come with the app.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd); F="$REPO/tests/archives/files"; U="$REPO/host/apple/Unpack"
T=$(mktemp -d "${TMPDIR:-/tmp}/mm-archives.XXXXXX"); trap 'rm -rf "$T"' EXIT
failed=0
chk() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; failed=1; fi; }

# damaged ones, beside the rest. The address sanitizer does not start everywhere: then without it
(
	how=address,undefined; echo 'int main(void) { return 0; }' > "$T/one.c"; cc -fsanitize=address "$T/one.c" -o "$T/one"
	perl -e 'alarm 10; exec @ARGV' "$T/one" 2>/dev/null || { how=undefined; echo "note the address sanitizer does not start here: damaged archives go without it"; }
	cc -O1 -g -Wall -Wextra -fsanitize=$how -fno-sanitize-recover=all -I"$U" "$REPO/tests/archives/damage.c" "$U/unpack.c" -o "$T/damage"
	ls "$F"/* | grep -v LOCK | tr '\n' '\0' | xargs -0 -n 1 -P 4 perl -e 'alarm 60; exec @ARGV' "$T/damage" 150
) > "$T/damage.log" 2>&1 & damage=$!

cc -O2 -Wall -Wextra -c "$U/unpack.c" -o "$T/unpack.o"
swiftc -module-cache-path "$REPO/build/modules" -import-objc-header "$U/unpack.h" "$REPO/host/apple/App/Archive.swift" "$REPO/host/apple/App/Drives.swift" \
	"$REPO/tests/archives/main.swift" "$T/unpack.o" -o "$T/archive-test"
python3 "$REPO/tests/archives/make.py" "$T"
C="$T/out/DOSBOOT"
un() { rm -rf "$T/out"; mkdir "$T/out"; "$T/archive-test" "$1" "$T/out" > "$T/why" 2>&1; }

for a in ARJ0.ARJ ARJ1.ARJ ARJ4.ARJ LH1.LZH LH5.LZH LH5H2.LZH PAK.ARC ZOO1.ZOO ZOO2.ZOO; do
	chk "$a unpacks" "un '$F/$a' && [ \"\$(cat '$T/why')\" = ${a%.*} ] && [ \"\$(ls '$C'/*/ | wc -l)\" -ge 7 ] && [ -f '$C/${a%.*}/PLAY.COM' ]"
done
chk "a file keeps its date" "un '$F/ARJ1.ARJ' && [ \"\$(stat -f %Sm -t %Y '$C/ARJ1/PLAY.COM')\" = 2026 ]"
chk "one with a password is refused, and leaves nothing" "! un '$F/ARJLOCK.ARJ' && grep -q password '$T/why' && [ -z \"\$(ls '$C' 2>/dev/null)\" ]"
chk "a good zip unpacks, deflated, stored, empty and in folders" \
	"un '$T/good.zip' && [ \"\$(grep -c hello '$C/GOOD/GAME/PLAY.BAT')\" = 500 ] && cmp -s '$C/GOOD/GAME/PLAY.BAT' '$C/GOOD/GAME/DATA/STORED.DAT' && [ -f '$C/GOOD/EMPTY.TXT' ] && [ ! -s '$C/GOOD/EMPTY.TXT' ]"
chk "one folder with everything in it is the folder" "un '$T/one folder.zip' && [ \"\$(cat '$T/why')\" = PLAYER ] && [ -f '$C/PLAYER/PLAY.BAT' ]"
for bad in up deep back; do
	chk "a zip that reaches outside its folder is refused, and leaves nothing ($bad)" \
		"! un '$T/$bad.zip' && grep -q 'not allowed' '$T/why' && [ -z \"\$(ls '$C' 2>/dev/null)\" ] && [ -z \"\$(find '$T' -name OUTSIDE.TXT)\" ]"
done
chk "a name from the top of the disk stays inside" "un '$T/root.zip' && [ -f '$C/ROOT/OUTSIDE.TXT' ] && [ ! -e /OUTSIDE.TXT ]"
chk "a link becomes a plain file, and leads nowhere" "un '$T/link.zip' && [ -f '$C/LINK/LINK' ] && [ ! -L '$C/LINK/LINK' ]"
chk "a zip cut short is refused" "! un '$T/cut.zip' && [ -z \"\$(ls '$C' 2>/dev/null)\" ]"
chk "a zip that lies about a size is refused, and leaves nothing" "! un '$T/liar.zip' && grep -q damaged '$T/why' && [ -z \"\$(ls '$C' 2>/dev/null)\" ]"

# what comes with the app: once, again with an update, and not when its folder is gone
ship() { "$T/archive-test" shipped "$T/ship" "$T/own"; }
P="$T/own/DOSBOOT/PLAYER"; mkdir "$T/ship"; cp "$T/one folder.zip" "$T/ship/PLAYER.zip"
chk "a program that comes with the app is put on C:, once" "ship && [ -f '$P/PLAY.BAT' ] && echo mine > '$P/MINE.TXT' && echo changed > '$P/PLAY.BAT' && ship && grep -q changed '$P/PLAY.BAT' && [ \"\$(ls '$T/own/DOSBOOT')\" = PLAYER ]"
cp "$T/one folder 2.zip" "$T/ship/PLAYER.zip"
chk "an update replaces its files and leaves the person's" "ship && grep -q second '$P/PLAY.BAT' && grep -q mine '$P/MINE.TXT' && [ \"\$(ls '$T/own/DOSBOOT')\" = PLAYER ]"
rm -rf "$P"; cp "$T/one folder.zip" "$T/ship/PLAYER.zip"
chk "one the person took away stays away" "ship && [ ! -e '$P' ]"
rc=0; wait $damage || rc=$?; cat "$T/damage.log"
chk "damaged archives never crash it" "[ $rc = 0 ]"
exit $failed
