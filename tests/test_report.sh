#!/bin/sh
# Tests what the host tells DOS about the machine (host/linux/report.c), on this computer's C compiler. Says nothing about a unit.
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CC=${CC:-cc}
W=$(mktemp -d "${TMPDIR:-/tmp}/report.XXXXXX") || exit 1; trap 'rm -rf "$W"' EXIT
"$CC" -std=gnu11 -O1 -Wall -Wextra -Werror -I"$REPO/host/linux" -o "$W/test_report" "$HERE/report/test_report.c" "$REPO/host/linux/report.c" || { echo "FAIL compile"; exit 1; }
"$W/test_report" "$W" "$REPO/config/r36s.conf"
