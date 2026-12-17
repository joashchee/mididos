#!/bin/sh
# The compatibility record (compat/programs.tsv) is well formed, and docs/COMPATIBILITY.md is what it makes.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
python3 "$REPO/scripts/compat-list.py" --check
cp "$REPO/docs/COMPATIBILITY.md" "${TMPDIR:-/tmp}/compat.before"
python3 "$REPO/scripts/compat-list.py" >/dev/null
if cmp -s "$REPO/docs/COMPATIBILITY.md" "${TMPDIR:-/tmp}/compat.before"; then echo "ok   docs/COMPATIBILITY.md is up to date"
else echo "FAIL docs/COMPATIBILITY.md was out of date (now rewritten): commit it"; exit 1; fi
