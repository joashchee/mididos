#!/usr/bin/env python3
"""Writes docs/COMPATIBILITY.md from compat/programs.tsv.   usage: compat-list.py [--check]"""
import csv, os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
COLS = ["id","program","version","maker","kind","licence","source","sha256","status","where_tested","mididos","date","interface","tested","not_tested","settings","notes"]
STATUS = {"works": "Works", "partly": "Partly", "fails": "Does not work"}
WHERE = {"unit": "a real R36S", "container": "a computer set up as an R36S (not a real unit)", "unit+container": "a real R36S and a computer set up as an R36S"}

def rows():
    with open(os.path.join(ROOT, "compat", "programs.tsv"), newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t"))

def check(rs):
    bad = []
    seen = set()
    for i, r in enumerate(rs, 2):
        if list(r.keys()) != COLS: bad.append(f"row {i}: columns differ")
        for c in ("id", "program", "version", "status", "where_tested", "mididos", "date", "interface", "tested", "not_tested"):
            if not (r.get(c) or "").strip(): bad.append(f"row {i}: {c} is empty")
        if r["status"] not in STATUS: bad.append(f"row {i}: status {r['status']!r}")
        if r["where_tested"] not in WHERE: bad.append(f"row {i}: where_tested {r['where_tested']!r}")
        if r["id"] in seen: bad.append(f"row {i}: id {r['id']} twice")
        seen.add(r["id"])
        if r["status"] == "partly" and not r["notes"].strip(): bad.append(f"row {i}: partly needs notes")
        if any(x in (r.get(c) or "") for c in COLS for x in ("/Users/", "~/")): bad.append(f"row {i}: a private path")
    return bad

def md(rs):
    out = ["# DOS programs tried with mididos", "",
           "What has been run under mididos, and what happened. **This is not a promise**: each entry says exactly what was tried, on what, and what was not.",
           "A program is listed only after someone ran it. Programs are not provided here; bring your own copy (the SHA-256 is of the archive that was tested).", "",
           "*Tested on a real R36S* means a handheld running Pockette. *Tested on a computer* means mididos on a computer set up as an R36S (same emulator and",
           "settings, no real sound output, speed or buttons): a good sign, not proof for the handheld.", ""]
    order = {"works": 0, "partly": 1, "fails": 2}
    rs = sorted(rs, key=lambda r: (order[r["status"]], r["kind"].lower(), r["program"].lower()))
    out += ["| Program | Version | Kind | Result | Tested on | Interface |", "|---|---|---|---|---|---|"]
    for r in rs:
        out.append(f"| [{r['program']}](#{r['id']}) | {r['version']} | {r['kind']} | {STATUS[r['status']]} | {'a real R36S' if r['where_tested']=='unit' else 'a computer' if r['where_tested']=='container' else 'both'} | {r['interface']} |")
    out.append("")
    for r in rs:
        out += [f'<a id="{r["id"]}"></a>', f"## {r['program']} {r['version']}", "",
                f"- **Result:** {STATUS[r['status']]}, tested on {WHERE[r['where_tested']]}, mididos {r['mididos']}, {r['date']}.",
                f"- **Kind:** {r['kind']}. **Licence:** {r['licence']}. **Source of the tested copy:** {r['source']} (SHA-256 `{r['sha256']}`)." if r["sha256"] else f"- **Kind:** {r['kind']}. **Licence:** {r['licence']}. **Source of the tested copy:** {r['source']}.",
                f"- **Interface it used:** {r['interface']}.",
                f"- **What was tried:** {r['tested']}.",
                f"- **Not tried:** {r['not_tested']}.",
                f"- **Settings to change:** {r['settings'] or 'none'}."]
        if r["notes"].strip(): out.append(f"- **Notes:** {r['notes']}.")
        out.append("")
    return "\n".join(out)

rs = rows()
bad = check(rs)
if bad:
    print("\n".join(bad), file=sys.stderr); sys.exit(1)
if "--check" in sys.argv:
    print(f"{len(rs)} programs, all rows fine")
else:
    open(os.path.join(ROOT, "docs", "COMPATIBILITY.md"), "w", encoding="utf-8").write(md(rs))
    print(f"docs/COMPATIBILITY.md: {len(rs)} programs")
