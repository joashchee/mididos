#!/bin/bash
# Copies the app's reports from a connected iPhone or iPad (one this Mac installs apps on) to build/reports. MIDIDOS_DEVICE names one of several.
set -eu
cd "$(dirname "$0")/.."
ID=${MIDIDOS_BUNDLE:-com.scorelessmusic.mididos}; J=$(mktemp); trap 'rm -f "$J"' EXIT
D=${MIDIDOS_DEVICE:-}
if [ -z "$D" ]; then
	xcrun devicectl list devices --json-output "$J" >/dev/null
	D=$(python3 -c '
import json, sys
found = [d["identifier"] for d in json.load(open(sys.argv[1]))["result"]["devices"] if d.get("hardwareProperties", {}).get("platform") in ("iOS", "iPadOS") and d.get("connectionProperties", {}).get("tunnelState") != "unavailable"]
print(found[0] if found else "")' "$J")
fi
[ -n "$D" ] || { echo "pull-reports: no iPhone or iPad is connected" >&2; exit 1; }
mkdir -p build/reports
xcrun devicectl device copy from --device "$D" --domain-type appDataContainer --domain-identifier "$ID" --source Documents/Reports --destination build/reports >/dev/null
N=$(find build/reports -name '*.txt' | sort | tail -1)
echo "$N"; python3 scripts/report-summary.py "$N"
