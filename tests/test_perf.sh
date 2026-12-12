#!/bin/sh
# The run report's own test (host/linux/perf.c): histograms and the advice, on this machine, no DOS and no SDL. Docker not needed.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$REPO/build/test"
cc -std=gnu11 -O1 -Wall -Wextra -o "$REPO/build/test/test_perf" "$REPO/tests/perf/test_perf.c" "$REPO/host/linux/perf.c"
"$REPO/build/test/test_perf"
