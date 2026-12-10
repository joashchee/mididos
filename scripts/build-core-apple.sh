#!/bin/sh
# Builds the DOSBox Pure core for Apple platforms with Xcode's tools: macos (Apple silicon, with the ARM64 recompiler) or ios
# (arm64 device, interpreter only: the App Store does not allow generating code). Into build/apple/. The apps that load it are
# not written yet.
#   scripts/build-core-apple.sh macos|ios
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
case "${1:-}" in macos|ios) P=$1 ;; *) echo "usage: $0 macos|ios" >&2; exit 2 ;; esac
SRC=$("$REPO/scripts/fetch-core.sh")
W="$REPO/build/apple/src-$P"; OUT="$REPO/build/apple"
rm -rf "$W"; mkdir -p "$OUT"; cp -R "$SRC" "$W"
rm -rf "$W/build"
J=${JOBS:-4}
# the iPhone SDK needs Xcode itself; use it for this run if only the command line tools are selected
if [ "$P" = ios ] && ! xcrun --sdk iphoneos --show-sdk-path >/dev/null 2>&1; then export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer; fi
if [ "$P" = macos ]; then
  make -C "$W" -j"$J" CXX="xcrun clang++" ARCHFLAGS="-arch arm64"
  cp "$W/dosbox_pure_libretro.dylib" "$OUT/"
else
  make -C "$W" -j"$J" platform=ios-arm64 IOSSDK="$(xcrun --sdk iphoneos --show-sdk-path)"
  cp "$W/dosbox_pure_libretro_ios.dylib" "$OUT/"
fi
ls -l "$OUT"/*.dylib
