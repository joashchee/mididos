#!/bin/bash
# The iPhone and iPad app. Makes build/ios/mididos-ios.xcodeproj (needs XcodeGen): open it, choose a team, pick the device, press Run.
#   scripts/build-app.sh check      instead, compiles and links everything for a device, unsigned
set -eu
cd "$(dirname "$0")/.."
sh scripts/fetch-parts.sh; sh scripts/check-licences.sh; sh scripts/licences.sh > build/LICENCES.txt
if [ "${1:-}" = check ]; then
	X=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}; BIN=$X/Toolchains/XcodeDefault.xctoolchain/usr/bin
	SDK=$X/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk; O=build/ios-check; mkdir -p $O
	T=build/parts/tiny386; Y=build/parts/ymfm/src
	F=(-target arm64-apple-ios16.0 -isysroot "$SDK" -O2 -w -Iengine -I$T -I$T/fast -I$Y -DI386_ENABLE_FPU -DI386_ENABLE_MMX -DUSE_FAST)
	jobs=()
	for f in engine/*.c $T/fast/fast.c $(ls $T/*.c | grep -v /i386.c); do "$BIN/clang" "${F[@]}" -c "$f" -o "$O/$(basename "$f").o" & jobs+=($!); done
	for f in engine/*.cpp $Y/*.cpp; do "$BIN/clang++" -std=c++17 "${F[@]}" -c "$f" -o "$O/$(basename "$f").o" & jobs+=($!); done
	for j in "${jobs[@]}"; do wait "$j"; done
	"$BIN/swiftc" -target arm64-apple-ios16.0 -sdk "$SDK" -O -parse-as-library -module-name mididos -module-cache-path $O/modules -Iengine \
		-import-objc-header app/bridge.h app/*.swift $O/*.o -lc++ -o $O/mididos
	echo "compiled and linked for iPhone and iPad: $O/mididos"; exit 0
fi
mkdir -p build/ios
xcodegen generate --quiet --spec app/project.yml --project build/ios
echo "open $PWD/build/ios/mididos-ios.xcodeproj"
