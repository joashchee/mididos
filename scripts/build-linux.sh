#!/bin/sh
# Builds mididos for 64-bit ARM Linux (Cortex-A35) in a Debian 12 container, into build/linux. Docker (or Colima) must be running.
# This is the test build. Pockette's image builds the same sources with its own toolchain.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
"$REPO/scripts/fetch-core.sh" >/dev/null
docker build -q -t mididos-build - >/dev/null <<'DOCKER'
FROM debian:12
RUN apt-get update && apt-get install -y --no-install-recommends build-essential pkg-config libsdl2-dev libasound2-dev ca-certificates unzip
DOCKER
docker run --rm --platform linux/arm64 -v "$REPO":/src -w /src mididos-build make -j"${JOBS:-4}"
ls -l "$REPO/build/linux"
