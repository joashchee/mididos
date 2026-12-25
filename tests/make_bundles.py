"""Bundles for tests/install_test.swift: good ones, and each kind of bad one. Argument: the folder to fill."""
import hashlib, json, os, sys, zipfile
to = sys.argv[1]; os.makedirs(to, exist_ok=True)
def make(name, files, change=None, zipped=None, crc=False, **more):
    m = dict(mdos=1, id='com.example.player', name='Player', version='1.0', folder='PLAYER', programs=[dict(name='Player', run='PLAY.COM')], files={k: hashlib.sha256(v).hexdigest() for k, v in files.items()})
    m.update(more)
    if change: change(m)
    with zipfile.ZipFile(f'{to}/{name}.mDOS', 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('MDOS.JSON', json.dumps(m))
        for k, v in (zipped or files).items(): z.writestr('FILES/' + k, v)
P = {'PLAY.COM': b'one', 'SET.CFG': b'plain', 'DOCS/A.TXT': b'a'}
make('one', P); make('one-b', {**P, 'PLAY.COM': b'one b'}, version='1.0.1'); make('two', {'PLAY.COM': b'two'}, version='1.10'); make('other', {'PLAY.COM': b'x'}, id='com.example.other', folder='OTHER')
make('bad-older', P, version='1.9')
make('bad-hash', P, zipped={**P, 'PLAY.COM': b'evil'}, version='2')
make('bad-extra', P, zipped={**P, 'MORE.COM': b'x'}, version='2')
make('bad-missing', P, zipped={'PLAY.COM': b'one'}, version='2')
for n, path in dict(up='../EVIL.COM', deep='DOCS/../../EVIL.COM', root='/EVIL.COM', drive='D:EVIL.COM', back='..\\EVIL.COM', long='LONGFILENAME.TXT', small='evil.com', device='NUL.TXT', empty='A//B', space='A B.TXT').items():
    make('bad-name-' + n, {**P, path: b'x'}, version='2')
make('bad-folder-up', P, version='2', folder='..'); make('bad-folder-path', P, version='2', folder='A/B'); make('bad-folder-taken', P, id='com.example.thief'); make('bad-folder-moves', P, version='2', folder='ELSEWHER')
make('bad-id', P, id='../../evil', version='2'); make('bad-version', P, version='two'); make('bad-newer-format', P, mdos=2, version='2')
make('bad-program', P, version='2', programs=[dict(name='P', run='SET.CFG')]); make('bad-no-program', P, version='2', programs=[])
open(f'{to}/bad-not-a-zip.mDOS', 'wb').write(b'hello' * 100)
good = open(f'{to}/two.mDOS', 'rb').read(); open(f'{to}/bad-cut.mDOS', 'wb').write(good[:len(good) // 2]); open(f'{to}/bad-empty.mDOS', 'wb').write(b'')
