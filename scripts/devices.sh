#!/bin/sh
# The iPhones and iPads this Mac can reach now, one a line: how, the identifier for that, and the device's own (UDID).
# new: iOS 17 and later, by Apple's devicectl, with a cable or by Wi-Fi. old: before iOS 17, which devicectl does not know; by ios-deploy (brew install ios-deploy), with a cable.
J=$(mktemp "${TMPDIR:-/tmp}/devices.XXXXXX"); trap 'rm -f "$J" "$J.old"' EXIT; xcrun devicectl list devices --json-output "$J" >/dev/null 2>&1 || echo '{}' > "$J"
if command -v ios-deploy >/dev/null; then ios-deploy --detect --no-wifi --timeout 4 > "$J.old" 2>/dev/null; else echo "devices: without ios-deploy, devices before iOS 17 are not seen" >&2; : > "$J.old"; fi
python3 -I -c '
import json, re, sys
seen = set()
for d in json.load(open(sys.argv[1])).get("result", {}).get("devices", []):
    h, c = d.get("hardwareProperties", {}), d.get("connectionProperties", {}); v = re.match(r"\d+", d.get("deviceProperties", {}).get("osVersionNumber") or "17")
    if h.get("platform") in ("iOS", "iPadOS") and c.get("tunnelState") != "unavailable" and int(v[0]) >= 17: seen.add(h.get("udid", "")); print("new", d["identifier"], h.get("udid", "-"))
for u in re.findall(r"Found ([0-9A-Fa-f-]{25,40}) ", open(sys.argv[2], errors="replace").read()):
    if u not in seen: seen.add(u); print("old", u, u)' "$J" "$J.old"
