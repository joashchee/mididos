"""Zips for tests/install_test.swift, good and bad, in the folder given."""
import sys, zipfile
def make(name, files):
    with zipfile.ZipFile(f'{sys.argv[1]}/{name}', 'w', zipfile.ZIP_DEFLATED) as z:
        for n, d in files: z.writestr(n, d)
make('one.zip', [('player/', b''), ('player/play.exe', b'MZ' * 99), ('player/setup.exe', b'MZ'), ('player/tools/A long name.exe', b'MZ'), ('player/readme first.txt', b'hello'), ('__MACOSX/player/._play.exe', b'x')])
make('up.zip', [('ok.txt', b'x'), ('../../up.com', b'x')]); make('aux.zip', [('ok.txt', b'x'), ('AUX.TXT', b'x')])
open(f'{sys.argv[1]}/text.zip', 'w').write('nothing of the kind ' * 9)
d = open(f'{sys.argv[1]}/one.zip', 'rb').read(); open(f'{sys.argv[1]}/cut.zip', 'wb').write(d[:len(d) // 2])
i = d.index(b'readme first.txt') + 16; open(f'{sys.argv[1]}/wrong.zip', 'wb').write(d[:i + 2] + bytes([d[i + 2] ^ 8]) + d[i + 3:])
