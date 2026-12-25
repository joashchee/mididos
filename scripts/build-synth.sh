#!/bin/sh
# The MIDI synthesizer as a library: build-synth.sh TARGET OUT.a      TARGET as rustc names it, aarch64-apple-ios for a device. Fetches nothing.
set -eu
cd "$(dirname "$0")/.."
export CARGO_TARGET_DIR="$PWD/build/rust" CARGO_HOME="$PWD/build/cargo" CARGO_NET_OFFLINE=true
export MACOSX_DEPLOYMENT_TARGET=13.0 IPHONEOS_DEPLOYMENT_TARGET=16.0
export RUSTFLAGS="--remap-path-prefix=$PWD=. --remap-path-prefix=$HOME=~"
CARGO=$(command -v cargo); [ -x "$HOME/.cargo/bin/cargo" ] && CARGO=$HOME/.cargo/bin/cargo
"$CARGO" build --quiet --release --manifest-path synth/Cargo.toml --target "$1"
cp "build/rust/$1/release/libmididosmidi.a" "$2"
