#!/bin/sh
# The identifiers of the iPhones and iPads this Mac can reach now, one a line.
J=$(mktemp); trap 'rm -f "$J"' EXIT; xcrun devicectl list devices --json-output "$J" >/dev/null
python3 -c '
import json, sys
for d in json.load(open(sys.argv[1]))["result"]["devices"]:
    if d.get("hardwareProperties", {}).get("platform") in ("iOS", "iPadOS") and d.get("connectionProperties", {}).get("tunnelState") != "unavailable": print(d["identifier"])' "$J"
