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
for m, k in ((new, 1), (old, 3)):                                      # GAME: 386 speed costs least, but shows too few pictures
    for s, a, p in (('full', 40, 60), ('fast486', 20, 60), ('slow486', 15, 58), ('pc386', 8, 20)): report(m, 'GAME', s, min(100, a * k), min(100, a * k), pictures=p)
report(new, 'BUSY', 'full', 60, 62); report(old, 'BUSY', 'full', 99, 101, late=2, rest=0); report(old, 'BUSY', 'pc386', 40, 45)       # too much for the old one at full speed
report(new, 'HEARD', 'full', 50, 50, extra='heard=good\n'); report(new, 'HEARD', 'pc386', 9, 10, extra='heard=slow\nnote=the song drags\n'); report(new, 'HEARD', 'slow486', 9, 20)
report(new, 'MUTE', 'full', 50, 50); report(new, 'MUTE', 'pc386', 9, 10, peak=0)
report(new, 'DIES', 'full', 50, 50, end='', where='two'); report(new, 'WARM', 'full', 50, 50, heat=2); report(new, 'AWAY', 'full', 50, 50, notes='# 9 s: background\n')
os.makedirs(T + '/dev'); open(T + '/dev/2026-12-26-999999-DEVICE.txt', 'w').write(f'mididos_report=1\ndevice={new}\nunit=aaaa\nbench=1 processor=372 synth=51 heat=0\nkind=device\npart_words=98.0\npart_calls=36.0\n# s\nsecond\tmips\treal\theat\tbattery\n' + '\n'.join(f'{s}\t300\t{300 if s < 45 else 210}\t0\t80' for s in range(1, 91)) + '\nend=done\n')
with zipfile.ZipFile(T + '/two.zip', 'w') as z: [z.write(f'{T}/two/{f}', 'Reports/' + f) for f in os.listdir(T + '/two')]
r = subprocess.run([sys.executable, '-I', H + '/scripts/baselines.py', T + '/one', T + '/dev', T + '/two.zip', T + '/two', '-o', T + '/out'], capture_output=True, text=True); print(r.stdout, r.stderr)
L = {(x['folder'], x['model']): x for x in csv.DictReader(open(T + '/out/launch.tsv'), delimiter='\t', quoting=csv.QUOTE_NONE)}; md = open(T + '/out/BASELINES.md').read()
sys.path.insert(0, H + '/scripts'); import baselines; check('models by name', baselines.called('iPad14,1') == 'iPad mini (6th generation)' and baselines.called('iPhone12,8') == 'iPhone SE (2nd generation)' and '| iPhone 15 | iPhone 6s |' in md)
check('the cheapest speed that shows every picture', L['GAME', new]['speed'] == 'slow486' and L['GAME', old]['speed'] == 'slow486' and '20 pictures a second of 60' in L['GAME', new]['why'])
check('a slow device gets a slower speed', L['BUSY', new]['speed'] == 'full' and L['BUSY', old]['speed'] == 'pc386')
check('what a person heard counts before figures', L['HEARD', new]['speed'] == 'full' and L['HEARD', new]['basis'] == 'heard' and 'the song drags' in md)
check('a speed without sound is not chosen', L['MUTE', new]['speed'] == 'full')
check('a run that ended the app is told, and once', L['DIES', new]['speed'] == 'none' and md.count('ended the app') == 1)
check('hot and background runs are no measure', ('WARM', new) not in L and ('AWAY', new) not in L and 'no good run: hot' in md)
D = {x['model']: x for x in csv.DictReader(open(T + '/out/devices.tsv'), delimiter='\t')}
check('the devices, fastest first, and what heat leaves', list(D) == [new, old] and D[new]['processor'] == '372' and D[new]['words_ms'] == '98.0' and D[new]['after_90_s_percent'] == '70')
check('the slowest model that keeps up', '| GAME |' in md and [l for l in md.splitlines() if l.startswith('| BUSY') and l.endswith('| iPhone 15 |')] != [])
sys.exit(bad > 0)
