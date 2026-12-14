#!/bin/sh
# Builds mididos for 64-bit ARM Linux (Cortex-A35) in a Debian 12 container with Rust, into build/linux, with the built-in
# synthesizer (SYNTH=0 leaves it out). Docker (or Colima) must be running.
# This is the test build. Pockette's image builds the same sources with its own toolchain.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
"$REPO/scripts/fetch-core.sh" >/dev/null
[ "${SYNTH:-1}" = 0 ] || "$REPO/scripts/fetch-soundfont.sh" >/dev/null   # the synthesizer's bank, 148 MB
docker build -q -t mididos-build - >/dev/null <<'DOCKER'
FROM rust:1-slim-bookworm
RUN apt-get update && apt-get install -y --no-install-recommends build-essential pkg-config libsdl2-dev libasound2-dev ca-certificates unzip
DOCKER
docker run --rm --platform linux/arm64 -v "$REPO":/src -w /src mididos-build make -j"${JOBS:-4}" SYNTH="${SYNTH:-1}"
ls -l "$REPO/build/linux"
