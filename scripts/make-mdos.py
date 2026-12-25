#!/usr/bin/env python3
"""Makes a .mDOS file (docs/MDOS.md) of a folder with a DOS program.
   make-mdos.py --id com.example.player --name Player --version 1.2.0 --folder PLAYER --run "PLAY.EXE" [--run "Name=PROG.EXE /H @386"]... [--skip GLOB]... FOLDER OUT.mDOS"""
import argparse, fnmatch, hashlib, json, os, re, sys, zipfile
a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
for n in ('id', 'name', 'version', 'folder'): a.add_argument('--' + n, required=True)
a.add_argument('--run', action='append', required=True); a.add_argument('--skip', action='append', default=[]); a.add_argument('source'); a.add_argument('out'); a = a.parse_args()
good = re.compile(r"(?!(?:CON|PRN|AUX|NUL|CLOCK\$|COM[1-9]|LPT[1-9])(?:\.|$))[A-Z0-9_\-~!#$%&'()@^{}]{1,8}(\.[A-Z0-9_\-~!#$%&'()@^{}]{1,3})?$")
files = {}
for top, folders, names in os.walk(a.source):
    folders[:] = sorted(f for f in folders if not f.startswith('.'))
    for n in sorted(names):
        full = os.path.join(top, n); path = os.path.relpath(full, a.source).replace(os.sep, '/').upper()
        if n.startswith('.') or any(fnmatch.fnmatch(path, s.upper()) for s in a.skip): continue
        if os.path.islink(full) or not all(good.match(p) for p in path.split('/')): sys.exit(f'make-mdos: {path} is not a name DOS has')
        if path in files: sys.exit(f'make-mdos: {path} is there twice')
        files[path] = open(full, 'rb').read()
if not good.match(a.folder) or '.' in a.folder: sys.exit('make-mdos: the folder needs a name of 8 letters at most, in capitals')
programs = []
for r in a.run:
    name, _, rest = r.rpartition('=') if '=' in r.split(' ')[0] or re.match(r'[^/]*=', r) else ('', '', r)
    words = rest.split(); speed = [w[1:] for w in words if w.startswith('@')]; words = [w for w in words if not w.startswith('@')]
    p = {'name': name or a.name, 'run': words[0].upper()}
    if p['run'] not in files: sys.exit(f"make-mdos: {p['run']} is not in {a.source}")
    if words[1:]: p['options'] = ' '.join(words[1:])
    if speed: p['speed'] = speed[0]
    programs.append(p)
m = {'mdos': 1, 'id': a.id, 'name': a.name, 'version': a.version, 'folder': a.folder, 'programs': programs, 'files': {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}}
with zipfile.ZipFile(a.out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:         # the same input gives the same file
    def put(n, d): i = zipfile.ZipInfo(n, (1996, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; z.writestr(i, d)
    put('MDOS.JSON', json.dumps(m, indent=1, ensure_ascii=False).encode())
    for k, v in files.items(): put('FILES/' + k, v)
print(f'{a.out}: {len(files)} files, {os.path.getsize(a.out)} bytes')
