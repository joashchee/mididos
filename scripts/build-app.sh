#!/bin/bash
# The iPhone and iPad app. Makes build/ios/mididos-ios.xcodeproj (needs XcodeGen): open it, choose a team, pick the device, press Run.
#   scripts/build-app.sh check      instead, compiles and links everything for a device, unsigned
set -eu
cd "$(dirname "$0")/.."
sh scripts/build-synth.sh aarch64-apple-ios build/libmidi-ios.a; mv build/libmidi-ios.a build/rust/
sh scripts/fetch-parts.sh; sh scripts/check-licences.sh; sh scripts/licences.sh > build/LICENCES.txt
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
	"$BIN/swiftc" -target arm64-apple-ios15.0 -sdk "$SDK" -O -parse-as-library -module-name mididos -module-cache-path $O/modules -Iengine \
		-import-objc-header app/bridge.h app/*.swift $O/*.o build/rust/libmidi-ios.a -framework CoreMIDI -framework CoreAudioKit -lc++ -o $O/mididos
	echo "compiled and linked for iPhone and iPad: $O/mididos"; exit 0
fi
mkdir -p build/ios
# the .mDOS files that come with the app: those in MIDIDOS_SHIPPED, or build/bundles; none are kept here
rm -rf build/Shipped; mkdir -p build/Shipped; for f in "${MIDIDOS_SHIPPED:-build/bundles}"/*.mDOS; do [ ! -f "$f" ] || { cp "$f" build/Shipped/; echo "with $(basename "$f")"; }; done
echo "The sound bank, 148 MB: fetched once"; sh scripts/fetch-soundfont.sh
# the team chosen in Xcode is kept when the project is made again
P=build/ios/mididos-ios.xcodeproj/project.pbxproj
export MIDIDOS_TEAM=${MIDIDOS_TEAM:-$(sed -n 's/.*DEVELOPMENT_TEAM = "\{0,1\}\([A-Z0-9]\{10\}\).*/\1/p' $P 2>/dev/null | head -1)}
xcodegen generate --quiet --spec app/project.yml --project build/ios
echo "open $PWD/build/ios/mididos-ios.xcodeproj"
