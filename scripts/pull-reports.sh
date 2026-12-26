#!/bin/bash
# Copies the app's reports from every connected iPhone and iPad (scripts/devices.sh) to build/reports, a folder for each, and works out the baselines
# (scripts/baselines.py). MIDIDOS_DEVICE names one of several, by either identifier; MIDIDOS_BUNDLE=com.scorelessmusic.mididos.testing takes the testing build's.
set -eu
cd "$(dirname "$0")/.."
ID=${MIDIDOS_BUNDLE:-com.scorelessmusic.mididos}; got=0; found=$(sh scripts/devices.sh | grep "${MIDIDOS_DEVICE:-.}" || true)
[ -n "$found" ] || { echo "pull-reports: no iPhone or iPad is connected" >&2; exit 1; }
while read -r how D udid; do
	T=build/reports/$(echo "$D" | tr -d - | cut -c1-8); mkdir -p "$T"
	if [ "$how" = new ]; then xcrun devicectl device copy from --device "$D" --domain-type appDataContainer --domain-identifier "$ID" --source Documents/Reports --destination "$T" >"$T/.log" 2>&1 </dev/null && ok=1 || ok=0
	else ios-deploy --id "$D" --no-wifi --bundle_id "$ID" --download=/Documents/Reports --to "$T" >"$T/.log" 2>&1 </dev/null && ok=1 || ok=0; fi
	N=$(find "$T" -name '*.txt' | awk -F/ '{print $NF "\t" $0}' | sort | tail -1 | cut -f2)
	if [ $ok = 1 ] && [ -n "$N" ]; then got=$((got + 1)); echo "== $(sed -n 's/^device=//p' "$N" | head -1): $(find "$T" -name '*.txt' | wc -l | tr -d ' ') reports, the newest $(basename "$N")"
	else echo "== $D: no reports ($(tail -1 "$T/.log"))" >&2; fi
done <<< "$found"
[ $got -gt 0 ] || { echo "pull-reports: no reports were found" >&2; exit 1; }
python3 scripts/collect-bench.py; python3 scripts/baselines.py
