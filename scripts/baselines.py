"""What the reports of many devices say together: the best launch options of each program on each model, and what a device must be able to do for it.
   python3 scripts/baselines.py [FOLDER...] [-o OUT]     folders of reports, or the .zip the testing app shares (default build/reports); writes OUT (default build/baselines):
BASELINES.md   to read: devices, programs by model, launch options, what went wrong     runs.tsv   every run, a row each
launch.tsv     program, speed, why, and what a device must do for it     devices.tsv   the measurements of each model
One speed for each program: a capped one is the same on every device that can do it, so what one device shows counts for all. A person's word comes first. Else the slowest is taken that
sounds as full speed does and begins within two seconds of it (bench/sound.tsv, compared on a Mac), with no run that failed, stayed silent or showed fewer pictures; a game does not go below a 486, as
the runs hardly play it. Where the sound cannot be compared the program keeps the speed it was set up with. A run in the background, on a hot device or shorter than 12 seconds is left out.
"""
import glob, os, re, statistics as st, sys, tempfile, zipfile
from collections import defaultdict
SPEEDS = ['xt', 'pc286', 'pc386', 'slow486', 'fast486', 'pentium', 'full']; NAMES = dict(zip(SPEEDS, ['PC XT', '286 AT', '386', '486', 'Fast 486', 'Pentium', 'As fast as it needs'])); MIPS = dict(zip(SPEEDS, [.4, 2, 8, 25, 50, 100, 1e9]))
BAD = {'sound', 'picture', 'slow', 'fast', 'input', 'fails'}
HERE = os.path.dirname(os.path.abspath(__file__))
def models_():
    """The models' names, from the app's own two tables."""
    try: t = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../app/Device.swift'), encoding='utf-8').read()
    except OSError: return {}
    n = {}
    for kind, table in zip(('iPhone', 'iPad'), re.findall(r'for l in """\n(.*?)"""', t, re.S)):
        for l in table.replace('\\\n', '').split('|'):
            w = l.split(); c = [x for x in w if re.fullmatch(r'\d+,\d+', x)]
            for x in c: n[kind + x] = ' '.join([kind] + w[len(c):])
    return n
NAMED = models_(); called = lambda m: NAMED.get(m, m)
def med(x): x = list(x); return st.median(x) if x else 0
def high(x, share=.95): x = sorted(x); return x[min(len(x) - 1, int(share * len(x)))] if x else 0
def read(path):
    head, rows, names, text = {}, [], None, open(path, encoding='utf-8', errors='replace').read()
    if not text.startswith('mididos_report='): return None
    for l in text.splitlines():
        if l.startswith('second\t'): names = l.split('\t')
        elif names and l[:1].isdigit() and l.count('\t') == len(names) - 1:
            try: rows.append(dict(zip(names, map(float, l.split('\t')))))
            except ValueError: pass
        elif l.startswith('#'): head.setdefault('notes', []).append(l[2:])
        elif re.match(r'(arguments|note|end|system)=', l): k, v = l.split('=', 1); head[k] = v
        else:
            for k, v in re.findall(r'(\w+)=(\S*)', l): head.setdefault(k, v) if k == 'heat' else head.__setitem__(k, v)
    head['file'] = os.path.basename(path); return head, rows
def run(h, rows):
    r = rows[5:]; g = lambda n: [x[n] for x in r if n in x]
    if len(rows) < 12: state = 'fault' if h.get('crashed') == '1' else 'ended the app' if 'end' not in h else 'short'
    elif 'end' not in h: state = 'ended the app'
    elif h.get('crashed') == '1' or h.get('divided') == '1': state = 'fault'
    elif any(re.match(r'\d+ s: background', n) for n in h.get('notes', [])): state = 'background'
    else:
        strained = sum(1 for x in rows[3:] if x['late'] + x['gaps'] > 0 and (x['load'] >= 80 or x['sound'] >= 50)); rest = med(a + b for a, b in zip(g('halted'), g('waited')))
        state = 'too much' if strained >= 3 or med(g('load')) > 92 and rest > 2 else 'hot' if min(g('heat')) >= 2 else 'fine'
    spent = [x['battery'] for x in rows if x.get('power') == 1 and x['battery'] >= 0]; hours = len(spent) / 3600
    rest = med(a + b for a, b in zip(g('halted'), g('waited')))
    return dict(folder=h.get('folder') or os.path.splitext(h.get('program', '?'))[0], program=h.get('program', '?'), model=h.get('device', '?'), unit=h.get('unit', '-'), speed=h.get('speed', 'full'), own=h.get('own_speed', ''), level=h.get('level', 'full'),
        vesa=h.get('vesa', '1'), alone='suite' in h, state=state, seconds=len(rows), load=med(g('load')), load_high=high(g('load')), mips=med(g('mips')), mips_high=high(g('mips')), rest=rest, app=med(g('app')), pictures=med(g('pictures')),
        sound=med(g('sound')), flat=med(g('load')) > 92 and rest <= 2, sound_ms=max(g('sound_longest_ms') or [0]), lost=int(sum(g('late')) + sum(g('gaps'))), peak=high(g('peak')) if g('peak') else -1, memory=max(g('memory_mb') or [0]), energy=med(x for x in g('energy_mw') if x >= 0) if any(x >= 0 for x in g('energy_mw')) else -1, slice_ms=max(g('slice_longest_ms') or [0]),
        heat_from=int(rows[0]['heat']) if rows else 0, heat_to=int(rows[-1]['heat']) if rows else 0, battery=round((spent[0] - spent[-1]) / hours) if hours >= .25 else '', heard=set(filter(None, h.get('heard', '').split(','))), note=h.get('note', ''), low=h.get('low_power', '0'), build=h.get('build', ''), file=h['file'])
def sounds():
    try: l = [x.rstrip('\n').split('\t') for x in open(os.path.join(HERE, '../bench/sound.tsv')) if x[0] != '#'][1:]
    except OSError: l = []
    d = defaultdict(dict); [d[x[0]].__setitem__(x[1], dict(alike=float(x[2]), itself=float(x[3]), start=float(x[4]), seconds=float(x[5]))) for x in l]; return d
def games():
    """The files of the known programs that are best with a gamepad."""
    try: return {l.split('\t')[1].split(',')[0] for l in open(os.path.join(HERE, '../known/programs.tsv'), encoding='utf-8') if l.rstrip('\n').endswith('\tpad')}
    except OSError: return set()
def choose(runs, sound, game):
    """The runs of one program on all models: its speed, on what grounds, and why."""
    by = defaultdict(list); own = next((r['own'] for r in runs if r['own']), None) or runs[-1]['speed']
    for r in runs:
        if r['state'] not in ('short', 'background', 'hot') and r['low'] != '1': by[r['speed']].append(r)
    if not by: return None
    heard = {}; no = {}
    for s, l in by.items():
        last = next((r['heard'] for r in sorted(l, key=lambda r: r['file'], reverse=True) if r['heard'] - {'unsure'}), set())
        if last: heard[s] = last
        if last & BAD: no[s] = 'a person: ' + ', '.join(sorted(last & BAD))
    good = [s for s, h in heard.items() if h == {'good'}]
    if good: return dict(speed=min(good, key=SPEEDS.index), basis='heard', why='a person called it good' + ''.join(f'; {NAMES[k]} not: {w}' for k, w in no.items()))
    full = sound.get('full'); loud = med(r['peak'] for r in by.get('full', [])) > 2000
    # pictures count only where it did its work: one that is still loading, or silent, shows others
    shows = lambda l: med(r['pictures'] for r in l if not loud or r['peak'] < 0 or r['peak'] > 200)
    def fewer(l):                                       # beside full speed on the same model and level: a light one draws 30 a second at most
        pairs = [(shows([r for r in l if (r['model'], r['level']) == m]), shows([r for r in by.get('full', []) if (r['model'], r['level']) == m])) for m in {(r['model'], r['level']) for r in l}]
        pairs = [(a, b) for a, b in pairs if b >= 5]; worst = min(pairs, key=lambda p: p[0] / p[1], default=None)
        return worst if worst and med(a / b for a, b in pairs) < .85 else None
    for s, l in by.items():
        if s in no: continue
        if s != 'full':
            fine = [r for r in l if r['state'] == 'fine']
            if len(fine) * 2 <= len(l): no[s] = max((r['state'] for r in l if r['state'] != 'fine'), key=[r['state'] for r in l].count)
            elif loud and any(0 <= r['peak'] <= 200 for r in l): no[s] = 'silent'
            elif fewer(l): no[s] = '%.0f pictures a second of %.0f' % fewer(l)
            elif game and SPEEDS.index(s) < SPEEDS.index('slow486'): no[s] = 'a game, which these runs hardly play'
    if own == 'full' and by.get('full') and not any(r['flat'] for r in by['full']): return dict(speed='full', basis='it rests', why='it rests at full speed, so a slower one saves nothing')
    if own != 'full' and full and full['seconds'] < 1: return dict(speed=own, basis='as set up', why='silent at full speed' + ''.join(f'; {NAMES[k]} not: {w}' for k, w in no.items()))
    if not full or full['itself'] < .9 or full['seconds'] < 5:
        return dict(speed=own if own not in no else 'full', basis='as set up', why=('its sound differs from one run to the next, or is too short' if full else 'its sound was not compared') + ''.join(f'; {NAMES[k]} not: {w}' for k, w in no.items()))
    for s, x in sound.items():
        if s == 'full' or s in no: continue
        if x['start'] < 0: no[s] = 'silent on a Mac'
        elif x['alike'] < .9 * x['itself']: no[s] = f"sounds different ({x['alike']:.2f}, and {x['itself']:.2f} is the same)"
        elif x['start'] > full['start'] + 2: no[s] = f"begins {x['start'] - full['start']:.0f} s later"
    left = [s for s in SPEEDS if s in sound and s not in no and (s in by or s == 'pentium')]        # Pentium: not among the first devices' runs
    s = left[0] if left else 'full'
    return dict(speed=s, basis='sound compared', why=(f"sounds the same ({sound[s]['alike']:.2f} of {sound[s]['itself']:.2f})" if s != 'full' else 'no slower one sounds the same') + ''.join(f'; {NAMES[k]} not: {w}' for k, w in no.items()))
def main(a):
    out = 'build/baselines'
    if '-o' in a: i = a.index('-o'); out = a[i + 1]; del a[i:i + 2]
    files = []; tmp = tempfile.TemporaryDirectory()
    for n, d in enumerate(a or ['build/reports']):
        if d.endswith('.zip'): zipfile.ZipFile(d).extractall(f'{tmp.name}/{n}'); d = f'{tmp.name}/{n}'
        files += glob.glob(d + '/**/*.txt', recursive=True) + glob.glob(d + '/*.txt')
    seen, runs, devices = set(), [], defaultdict(list)
    for f in sorted(set(files), key=os.path.basename):
        x = read(f)
        if not x or (x[0]['file'], x[0].get('unit')) in seen: continue            # pulled twice, or from a zip as well
        h, rows = x; seen.add((h['file'], h.get('unit')))
        if 'bench' in h or h.get('kind') == 'device': devices[h.get('device', '?')].append((h, rows if h.get('kind') == 'device' else []))
        if h.get('kind') != 'device': runs.append(run(h, rows))
    os.makedirs(out, exist_ok=True); by = defaultdict(lambda: defaultdict(list))
    for r in runs: by[r['folder']][r['model']].append(r)
    power = {}; rows = []
    parts = ['words', 'copies', 'maths', 'planes', 'ports', 'calls']
    for m, l in devices.items():
        cool = [h for h, _ in l if 'processor' in h and int(h.get('heat', 0)) <= 1]; power[m] = max((float(h['processor']) for h in cool), default=0)
        long = [(h, r) for h, r in l if h.get('kind') == 'device' and len(r) >= 30]; keeps = max((med(x['real'] for x in r[-15:]) / med(x['real'] for x in r[2:12]) for _, r in long if med(x['real'] for x in r[2:12])), default=0)
        rows.append([m, f'{power[m]:.0f}', f"{max((float(h.get('synth', 0)) for h in cool), default=0):.0f}"] + [min((h['part_' + p] for h, _ in long if float(h.get('part_' + p, -1)) > 0), key=float, default='') for p in parts] + [f'{keeps * 100:.0f}' if keeps else '', str(len({h.get('unit') for h, _ in l}))])
    rows.sort(key=lambda r: -float(r[1])); models = [r[0] for r in rows] + sorted({r['model'] for r in runs} - {r[0] for r in rows})
    head = ['model', 'processor', 'synth'] + [p + '_ms' for p in parts] + ['after_90_s_percent', 'units']
    open(out + '/devices.tsv', 'w').write('\n'.join('\t'.join(r) for r in [head] + rows) + '\n')
    keys = [k for k in (runs[0] if runs else {})]; show = lambda v: ','.join(sorted(v)) if isinstance(v, set) else f'{v:.1f}' if isinstance(v, float) else str(v)
    open(out + '/runs.tsv', 'w').write('\n'.join(['\t'.join(keys)] + ['\t'.join(show(r[k]) for k in keys) for r in sorted(runs, key=lambda r: (r['folder'], r['model'], r['speed'], r['file']))]) + '\n')
    table = lambda h, r: '\n'.join(['| ' + ' | '.join(h) + ' |', '|' + '---|' * len(h)] + ['| ' + ' | '.join(map(str, x)) + ' |' for x in r]) + '\n'
    launch, wide, need, wrong = [], [], [], []; sound, play = sounds(), games()
    for f in sorted(by):
        c = choose([r for l in by[f].values() for r in l], sound.get(f, {}), next(iter(by[f].values()))[0]['program'] in play)
        if c:
            launch.append([f, c['speed'], c['basis'], f"{MIPS[c['speed']] * 1.5:.0f}" if c['speed'] != 'full' else '', c['why']]); cells = []
            for m in models:
                l = [r for r in by[f].get(m, []) if r['speed'] == c['speed'] and r['state'] in ('fine', 'too much')]; u = [r for r in by[f].get(m, []) if r['speed'] == 'full' and r['state'] in ('fine', 'too much')]
                cells.append(('' if not any(by[f].get(m, [])) else 'not run at it') if not l else '**too much**' if sum(r['state'] == 'too much' for r in l) * 2 >= len(l) else f"{med(r['load'] for r in l):.0f} %" + (' \u2020' if all(r['flat'] for r in l) else '') + (f" ({med(r['load'] for r in u):.0f})" if u and c['speed'] != 'full' else '') + (f", {med(r['energy'] for r in l if r['energy'] >= 0):.0f} mW" if any(r['energy'] >= 0 for r in l) else ''))
            wide.append([f, NAMES[c['speed']], c['basis'], *cells])
        full = [r for l in by[f].values() for r in l if r['speed'] == 'full' and r['state'] in ('fine', 'too much') and r['seconds'] >= 12]
        if full:
            rests = [r for r in full if r['rest'] > 5]; w = high([r['mips_high'] for r in rests]) if rests else None
            weakest = [m for m in reversed(models) if any(r['model'] == m and r['state'] == 'fine' for r in full)]
            need.append([f, f'{w:.0f}' if w is not None else 'never rests', f"{med(r['sound'] for r in full):.0f} %", f"{max(r['memory'] for r in full):.0f}" if max(r['memory'] for r in full) else '', called(weakest[0]) if weakest else 'none yet'])
        for l in by[f].values():
            for r in l:
                if r['state'] in ('fault', 'ended the app', 'too much') or r['heard'] & BAD or r['note']: wrong.append([f, called(r['model']), NAMES.get(r['speed'], r['speed']), r['state'] if r['state'] != 'fine' else ', '.join(sorted(r['heard'])), r['note'], r['file']])
    open(out + '/launch.tsv', 'w').write('\n'.join('\t'.join(r) for r in [['folder', 'speed', 'basis', 'least_processor', 'why']] + launch) + '\n')
    used = [r for r in runs if r['state'] == 'fine']
    open(out + '/BASELINES.md', 'w').write(f"""# Baselines: {len(by)} programs, {len(models)} device model{'s' * (len(models) != 1)}

{len(runs)} runs, {len(used)} of them good to go by, {sum(1 for r in runs if r['heard'] - {'unsure'})} judged by a person. Made by `scripts/baselines.py`.

## Devices

Processor: million DOS instructions a second, mixing sound; synth: times real time; the parts in milliseconds, less is better; after 90 s: what is left of its speed.

{table(head, [[called(r[0])] + r[1:] for r in rows])}
## The speed for each program

And the machine's share of one core with it on each model, in brackets that of full speed. A light load runs on a slow core at a low clock, so half the load is far less than half the energy: where the system tells it, in milliwatts. \u2020 the whole processor without a rest, at full speed: a program that never rests looks the same there as one that cannot keep up; listen.

{table(['program', 'speed', 'on what grounds'] + [called(m) for m in models], wide)}
## Why

{table(['program', 'speed', 'why'], [[l[0], NAMES[l[1]], l[4]] for l in launch if l[2] not in ('as set up', 'it rests') or 'not:' in l[4]])}
## What each program needs

At full speed: the most million instructions a second it used when it rests between (its real need; compare with a device's processor), the sound thread's share, the app's memory in MB, and the slowest model that kept up.

{table(['program', 'needs', 'sound thread', 'memory', 'slowest model that keeps up'], need)}
## What went wrong

{table(['program', 'model', 'speed', 'what', 'note', 'report'], wrong) if wrong else 'Nothing.'}
""")
    print(f"{len(runs)} runs, {len(by)} programs, {len(models)} device model{'s' * (len(models) != 1)}: {out}/BASELINES.md")
if __name__ == '__main__': os.chdir(os.getcwd()); main(sys.argv[1:])
