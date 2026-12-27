#!/bin/sh
# Builds the DOSBox Pure core for Apple platforms with Xcode's tools: macos (Apple silicon, with the ARM64 recompiler),
# macos-intel, or ios (arm64 device, interpreter only: the App Store does not allow generating code). Into build/apple/.
# A core already built from the same source, by the same script and tools, is kept; MIDIDOS_REBUILD=1 builds it anew.
#   scripts/build-core-apple.sh macos|macos-intel|ios
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
case "${1:-}" in macos|macos-intel|ios) P=$1 ;; *) echo "usage: $0 macos|macos-intel|ios" >&2; exit 2 ;; esac
SRC=$("$REPO/scripts/fetch-core.sh")
W="$REPO/build/apple/src-$P"; OUT="$REPO/build/apple"
J=${JOBS:-4}
# the iPhone SDK needs Xcode itself; use it for this run if only the command line tools are selected
if [ "$P" = ios ] && ! xcrun --sdk iphoneos --show-sdk-path >/dev/null 2>&1; then export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer; fi
case $P in
  macos) LIB="$OUT/dosbox_pure_libretro.dylib"; SDK=macosx ;;
  macos-intel) LIB="$OUT/intel/dosbox_pure_libretro.dylib"; SDK=macosx ;;
  ios) LIB="$OUT/dosbox_pure_libretro_ios.dylib"; SDK=iphoneos ;;
esac
# what the core is made from (a Linux build leaves its objects and its .so in the same tree: neither is source): every source file's name and content, this script, the compiler, the SDK and the flags of the environment
sum() { shasum -a 256 | cut -d' ' -f1; }
MADE_FROM=$({ (cd "$SRC" && find . -path ./build -prune -o -type f ! -name .pin ! -name "dosbox_pure_libretro*.so" -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256)
  cat "$0"; xcrun --sdk $SDK clang++ --version; xcrun --sdk $SDK --show-sdk-path; xcrun --sdk $SDK --show-sdk-build-version
  echo "${CFLAGS:-}|${CXXFLAGS:-}|${CPPFLAGS:-}|${LDFLAGS:-}|${MAKEFLAGS:-}|${MACOSX_DEPLOYMENT_TARGET:-}"; } | sum)
STAMP="$OUT/made-$P"
if [ -z "${MIDIDOS_REBUILD:-}" ] && [ -f "$LIB" ] && [ "$(cat "$STAMP" 2>/dev/null || true)" = "$MADE_FROM $(sum < "$LIB")" ]; then
  echo "The $P core is up to date: $LIB"
  exit 0
fi
rm -f "$STAMP"; rm -rf "$W"; mkdir -p "$OUT"; mkdir "$W"
(cd "$SRC" && tar cf - --exclude ./build --exclude "./dosbox_pure_libretro*.so" .) | tar xf - -C "$W"
if [ "$P" = macos ]; then
  make -C "$W" -j"$J" CXX="xcrun clang++" ARCHFLAGS="-arch arm64"
  cp "$W/dosbox_pure_libretro.dylib" "$OUT/"
elif [ "$P" = macos-intel ]; then
  make -C "$W" -j"$J" CXX="xcrun clang++ -arch x86_64" ARCHFLAGS="-arch x86_64" MAKE_CPUFLAGS="-DPAGESIZE=4096"
  mkdir -p "$OUT/intel"
  cp "$W/dosbox_pure_libretro.dylib" "$OUT/intel/"
else
  make -C "$W" -j"$J" platform=ios-arm64 IOSSDK="$(xcrun --sdk iphoneos --show-sdk-path)"
  cp "$W/dosbox_pure_libretro_ios.dylib" "$OUT/"
fi
echo "$MADE_FROM $(sum < "$LIB")" > "$STAMP"
ls -l "$LIB"
