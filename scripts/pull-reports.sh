#!/bin/bash
# Copies the app's reports from every connected iPhone and iPad (cable, or Wi-Fi when this Mac knows it) to build/reports, a folder for each, and works out
# the baselines (scripts/baselines.py). MIDIDOS_DEVICE names one of several; MIDIDOS_BUNDLE=com.scorelessmusic.mididos.testing takes the testing build's.
set -eu
cd "$(dirname "$0")/.."
ID=${MIDIDOS_BUNDLE:-com.scorelessmusic.mididos}; got=0
for D in ${MIDIDOS_DEVICE:-$(sh scripts/devices.sh)}; do
	T=build/reports/$(echo "$D" | tr -d - | cut -c1-8); mkdir -p "$T"
	if xcrun devicectl device copy from --device "$D" --domain-type appDataContainer --domain-identifier "$ID" --source Documents/Reports --destination "$T" >/dev/null 2>"$T/.error"; then
		got=$((got + 1)); N=$(find "$T" -name '*.txt' | sort | tail -1); echo "== $(sed -n 's/^device=//p' "$N" | head -1): $(find "$T" -name '*.txt' | wc -l | tr -d ' ') reports, the newest $(basename "$N")"
	else echo "== $D: no reports ($(tail -1 "$T/.error"))" >&2; fi
done
[ $got -gt 0 ] || { echo "pull-reports: no iPhone or iPad with reports is connected" >&2; exit 1; }
python3 scripts/collect-bench.py; python3 scripts/baselines.py
