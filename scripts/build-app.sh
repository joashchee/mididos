#!/bin/bash
# The iPhone and iPad app. Makes build/ios/mididos-ios.xcodeproj (needs XcodeGen): open it, choose a team, pick the device, press Run.
# MIDIDOS_SHIPPED=FOLDER puts the DOS programs of shipped/PIN into it.
# MIDIDOS_TESTING=FOLDER makes the testing build instead, MIDIDOS Test: an app of its own beside the real one, with the programs of FOLDER/TESTS.tsv
# to try, and those of FOLDER/TESTFILE.zip, if it is there, on D:. For the maker's own devices: never sent to anyone. Its project is build/ios-testing; build/ios never has any of it.
#   scripts/build-app.sh check      instead, compiles and links everything for a device, unsigned
set -eu
cd "$(dirname "$0")/.."
sh scripts/build-synth.sh aarch64-apple-ios build/libmidi-ios.a; mv build/libmidi-ios.a build/rust/
sh scripts/fetch-parts.sh; sh scripts/check-licences.sh; sh scripts/take-shipped.sh; sh scripts/licences.sh > build/LICENCES.txt
D=(); SPEC=app/project.yml; OUT=build/ios; NAME=mididos-ios
if [ -n "${MIDIDOS_TESTING:-}" ]; then
	[ -f "$MIDIDOS_TESTING/TESTS.tsv" ] || { echo "build-app: no TESTS.tsv in $MIDIDOS_TESTING" >&2; exit 1; }
	rm -rf build/ios-testing/Testing; mkdir -p build/ios-testing/Testing; cp "$MIDIDOS_TESTING"/*.zip "$MIDIDOS_TESTING/TESTS.tsv" build/ios-testing/Testing/
	D=(-D MIDIDOS_TESTING); SPEC=app/testing.yml; OUT=build/ios-testing; NAME=mididos-testing; echo "TESTING BUILD, not for release: $(ls build/ios-testing/Testing/*.zip | wc -l | tr -d ' ') archives with it"
fi
# which sources a device's report speaks of
echo "$(git rev-parse --short ios 2>/dev/null || git rev-parse --short HEAD 2>/dev/null || echo none)+$(cat engine/* app/*.swift parts/PIN | shasum -a 256 | cut -c1-8)" > build/BUILD.txt
if [ "${1:-}" = check ]; then
	X=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}; BIN=$X/Toolchains/XcodeDefault.xctoolchain/usr/bin
	SDK=$X/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk; O=build/ios-check; mkdir -p $O
	T=build/parts/tiny386; Y=build/parts/ymfm/src
	F=(-target arm64-apple-ios15.0 -isysroot "$SDK" -O2 -w -Iengine -I$T -I$T/fast -I$Y -DI386_ENABLE_FPU -DI386_ENABLE_MMX -DUSE_FAST -DFAST_PD)
	jobs=()
	"$BIN/clang" "${F[@]}" -include unistd.h -Dusleep=machine_rest -c engine/cpu.c -o $O/cpu.c.o & jobs+=($!)
	for f in $(ls engine/*.c | grep -v /cpu.c) $(ls $T/*.c | grep -v /i386.c); do "$BIN/clang" "${F[@]}" -c "$f" -o "$O/$(basename "$f").o" & jobs+=($!); done
	for f in engine/*.cpp $Y/*.cpp; do "$BIN/clang++" -std=c++17 "${F[@]}" -c "$f" -o "$O/$(basename "$f").o" & jobs+=($!); done
	for j in "${jobs[@]}"; do wait "$j"; done
	"$BIN/swiftc" -target arm64-apple-ios15.0 -sdk "$SDK" -O ${D[@]+"${D[@]}"} -parse-as-library -module-name mididos -module-cache-path $O/modules -Iengine \
		-import-objc-header app/bridge.h app/*.swift $O/*.o build/rust/libmidi-ios.a -framework CoreMIDI -framework CoreAudioKit -lc++ -o $O/mididos
	echo "compiled and linked for iPhone and iPad: $O/mididos"; exit 0
fi
mkdir -p $OUT
echo "The sound bank, 148 MB: fetched once"; sh scripts/fetch-soundfont.sh
# the team chosen in Xcode is kept when the project is made again
P=build/ios/mididos-ios.xcodeproj/project.pbxproj
export MIDIDOS_TEAM=${MIDIDOS_TEAM:-$(sed -n 's/.*DEVELOPMENT_TEAM = "\{0,1\}\([A-Z0-9]\{10\}\).*/\1/p' $P 2>/dev/null | head -1)}
xcodegen generate --quiet --spec $SPEC --project $OUT
echo "open $PWD/$OUT/$NAME.xcodeproj"
