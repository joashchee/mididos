"""scripts/baselines.py with reports made here, of two models whose answers are known. baselines_test.py EMPTY_FOLDER"""
import csv, os, subprocess, sys, zipfile
T = sys.argv[1]; H = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); n = 0; bad = 0
COLS = 'second load mips halted waited pictures sound sound_longest_ms late gaps heat battery app power brightness memory_mb slice_longest_ms peak'.split()
def report(model, folder, speed, load, app, pictures=60, rest=50, late=0, heat=0, peak=9000, seconds=25, end='end=25 s, stopped', extra='', unit='aaaa', notes='', where='one'):
    global n; n += 1; os.makedirs(f'{T}/{where}', exist_ok=True)
    rows = '\n'.join('\t'.join(map(str, [s, load, 100, rest, 0, pictures, 5, 0.4, late, 0, heat, 80, app, 1, 50, 200, 3, peak])) for s in range(1, seconds + 1))
    open(f'{T}/{where}/2026-12-26-{n:06d}-{folder}.txt', 'w').write(f'mididos_report=1\nbuild=x release\ndevice={model}\nunit={unit}\nsystem=iOS 26.6\ncores=6 memory_mb=5686 low_power=0\nlevel=full\nbench=1 processor={370 if model == "iPhone15,4" else 90} synth=50 heat=0\nprogram={folder}.EXE options=0 speed={speed} vesa=1\nfolder={folder}\nsuite=s run=1/8 own_speed=full cooled=0\n# why\n' + '\t'.join(COLS) + '\n' + notes + rows + f'\n{extra}{end}\n')
def check(what, ok):
    global bad; print(('PASS ' if ok else 'FAIL ') + what); bad += not ok
new, old = 'iPhone15,4', 'iPhone8,1'
for m, k in ((new, 1), (old, 2)):                                      # IT, whose sound was compared (bench/sound.tsv): the same at 486, another at 386
    for s, a in (('full', 99), ('fast486', 40), ('slow486', 30), ('pc386', 10)): report(m, 'IT', s, min(99, a * k), min(99, a * k), rest=0)
for s, p in (('full', 60), ('fast486', 60), ('slow486', 20), ('pc386', 9)): report(new, 'QSEQ', s, 99, 99, pictures=p, rest=0)          # the same sound at every speed, but not the pictures
for s in ('full', 'fast486', 'slow486', 'pc386'): report(new, 'BASS', s, 99, 99, rest=0)       # another sound at any slower one
for s in ('full', 'fast486', 'slow486', 'pc386'): report(new, 'JUKEMP3', s, 99, 99, rest=0)       # the same at Pentium, which was not run, and at none slower
report(old, 'LIGHT', 'fast486', 90, 90, pictures=30); report(new, 'LIGHT', 'fast486', 40, 40); report(new, 'LIGHT', 'full', 99, 99, rest=0)
report(new, 'RESTS', 'full', 30, 30); report(new, 'RESTS', 'pc386', 9, 10)
report(new, 'HEARD', 'full', 99, 99, rest=0); report(new, 'HEARD', 'pc386', 9, 10, extra='heard=slow\nnote=the song drags\n'); report(old, 'HEARD', 'slow486', 9, 20, extra='heard=good\n')
report(new, 'BUSY', 'full', 60, 62); report(old, 'BUSY', 'full', 99, 101, late=2, rest=0)
report(new, 'DIES', 'full', 50, 50, end='', where='two'); report(new, 'WARM', 'full', 50, 50, heat=2); report(new, 'AWAY', 'full', 50, 50, notes='# 9 s: background\n')
os.makedirs(T + '/dev'); open(T + '/dev/2026-12-26-999999-DEVICE.txt', 'w').write(f'mididos_report=1\ndevice={new}\nunit=aaaa\nbench=1 processor=372 synth=51 heat=0\nkind=device\npart_words=98.0\npart_calls=36.0\n# s\nsecond\tmips\treal\theat\tbattery\n' + '\n'.join(f'{s}\t300\t{300 if s < 45 else 210}\t0\t80' for s in range(1, 91)) + '\nend=done\n')
with zipfile.ZipFile(T + '/two.zip', 'w') as z: [z.write(f'{T}/two/{f}', 'Reports/' + f) for f in os.listdir(T + '/two')]
r = subprocess.run([sys.executable, '-I', H + '/scripts/baselines.py', T + '/one', T + '/dev', T + '/two.zip', T + '/two', '-o', T + '/out'], capture_output=True, text=True); print(r.stdout, r.stderr)
L = {x['folder']: x for x in csv.DictReader(open(T + '/out/launch.tsv'), delimiter='\t', quoting=csv.QUOTE_NONE)}; md = open(T + '/out/BASELINES.md').read()
sys.path.insert(0, H + '/scripts'); import baselines; check('models by name', baselines.called('iPad14,1') == 'iPad mini (6th generation)' and baselines.called('iPhone12,8') == 'iPhone SE (2nd generation)' and '| iPhone 15 | iPhone 6s |' in md)
check('the slowest speed that sounds the same, one for all devices', L['IT']['speed'] == 'slow486' and L['IT']['basis'] == 'sound compared' and 'sounds different' in L['IT']['why'])
check('not one that shows fewer pictures', L['QSEQ']['speed'] == 'fast486' and '20 pictures a second of 60' in L['QSEQ']['why'])
check('Pentium, when it is the slowest that sounds the same', L['JUKEMP3']['speed'] == 'pentium')
check('what is chosen is never among what is not', all(baselines.NAMES[x['speed']] + ' not:' not in x['why'] for x in L.values()))
check('pictures are compared on one model only', 'pictures' not in L['LIGHT']['why'])
check('none, when no slower one sounds the same', L['BASS']['speed'] == 'full')
check('nor when the program rests', L['RESTS']['speed'] == 'full' and L['RESTS']['basis'] == 'it rests')
check('a person counts first, whatever the device', L['HEARD']['speed'] == 'slow486' and L['HEARD']['basis'] == 'heard' and 'the song drags' in md)
check('too much for a slow device is told', [l for l in md.splitlines() if l.startswith('| BUSY') and '**too much**' in l] != [])
check('a run that ended the app is told, and once', md.count('| ended the app |') == 1)
check('hot and background runs are no measure', 'WARM' not in L and 'AWAY' not in L)
D = {x['model']: x for x in csv.DictReader(open(T + '/out/devices.tsv'), delimiter='\t')}
check('the devices, fastest first, and what heat leaves', list(D) == [new, old] and D[new]['processor'] == '372' and D[new]['words_ms'] == '98.0' and D[new]['after_90_s_percent'] == '70')
check('the slowest model that keeps up', [l for l in md.splitlines() if l.startswith('| BUSY') and l.endswith('| iPhone 15 |')] != [])
sys.exit(bad > 0)
