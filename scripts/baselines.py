"""What the reports of many devices say together: the best launch options of each program on each model, and what a device must be able to do for it.
   python3 scripts/baselines.py [FOLDER...] [-o OUT]     folders of reports, or the .zip the testing app shares (default build/reports); writes OUT (default build/baselines):
BASELINES.md   to read: devices, programs by model, launch options, what went wrong     runs.tsv   every run, a row each
launch.tsv     program, model, speed and why     devices.tsv   the measurements of each model
How a speed is chosen: of the speeds tried on a model, those that kept up (no lost sound under load, no fault, pictures and sound as at the best speed) and that no person
called wrong; of these the one that costs the whole app least, the faster of two that cost the same. "heard" says a person called that speed good; else it is by figures only, and
nobody has listened. A run that was in the background, on a hot device or shorter than 12 seconds is left out."""
import glob, os, re, statistics as st, sys, tempfile, zipfile
from collections import defaultdict
SPEEDS = ['xt', 'pc286', 'pc386', 'slow486', 'fast486', 'full']; NAMES = dict(zip(SPEEDS, ['PC XT', '286 AT', '386', '486', 'Fast 486', 'As fast as it needs'])); MIPS = dict(zip(SPEEDS, [.4, 2, 8, 25, 50, 1e9]))
BAD = {'sound', 'picture', 'slow', 'fast', 'input', 'fails'}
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
        sound=med(g('sound')), flat=med(g('load')) > 92 and rest <= 2, sound_ms=max(g('sound_longest_ms') or [0]), lost=int(sum(g('late')) + sum(g('gaps'))), peak=high(g('peak')) if g('peak') else -1, memory=max(g('memory_mb') or [0]), slice_ms=max(g('slice_longest_ms') or [0]),
        heat_from=int(rows[0]['heat']) if rows else 0, heat_to=int(rows[-1]['heat']) if rows else 0, battery=round((spent[0] - spent[-1]) / hours) if hours >= .25 else '', heard=set(filter(None, h.get('heard', '').split(','))), note=h.get('note', ''), low=h.get('low_power', '0'), build=h.get('build', ''), file=h['file'])
def choose(runs):
    """The runs of one program on one model: speed, figures and why, or None."""
    by = defaultdict(list)
    for r in runs:
        if r['state'] not in ('short', 'background', 'hot') and r['low'] != '1': by[r['speed']].append(r)
    if not by: return None
    best = max((med(r['pictures'] for r in l if r['state'] == 'fine') for l in by.values() if any(r['state'] == 'fine' for r in l)), default=0); sounding = any(r['peak'] > 200 for l in by.values() for r in l if r['state'] == 'fine')
    good, no = {}, {}
    for s, l in by.items():
        fine = [r for r in l if r['state'] == 'fine']; said = set().union(*(r['heard'] for r in l))
        # the last word is the newest a person gave
        last = next((r['heard'] for r in sorted(l, key=lambda r: r['file'], reverse=True) if r['heard'] - {'unsure'}), set())
        if last & BAD: no[s] = 'a person: ' + ', '.join(sorted(last & BAD)); continue
        if len(fine) * 2 <= len(l): no[s] = max((r['state'] for r in l if r['state'] != 'fine'), key=[r['state'] for r in l].count); continue
        if best >= 5 and med(r['pictures'] for r in fine) < .85 * best: no[s] = f"{med(r['pictures'] for r in fine):.0f} pictures a second of {best:.0f}"; continue
        if sounding and all(0 <= r['peak'] <= 200 for r in fine): no[s] = 'silent'; continue
        good[s] = dict(app=med(r['app'] for r in fine), load=med(r['load'] for r in fine), heard='good' in last, runs=len(fine), flat=all(r['flat'] for r in fine))
    if not good: return dict(speed=None, why='; '.join(f'{NAMES[s]}: {w}' for s, w in no.items()), tried=len(by))
    pool = {s: g for s, g in good.items() if g['heard']} or good                 # what a person called good goes before what only counts well
    least = min(g['app'] for g in pool.values()); s = max((s for s, g in pool.items() if g['app'] <= least + 3), key=SPEEDS.index)
    return dict(speed=s, heard=good[s]['heard'], tried=len(by), why='; '.join([f"{NAMES[k]} {g['app']:.0f} %" for k, g in sorted(good.items(), key=lambda x: -SPEEDS.index(x[0]))] + [f'{NAMES[k]} not: {w}' for k, w in no.items()]), **{k: good[s][k] for k in ('app', 'load', 'flat')})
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
    launch, wide, need, wrong = [], [], [], []
    for f in sorted(by):
        cells, picks = [], []
        for m in models:
            c = choose(by[f][m]) if by[f].get(m) else None
            if not c: cells.append('no good run: ' + ', '.join(sorted({r['state'] for r in by[f][m]})) if by[f].get(m) else ''); continue
            launch.append([f, m, c['speed'] or 'none', 'heard' if c.get('heard') else 'figures', str(c['tried']), f"{c.get('app', 0):.0f}", c['why']]); picks += [c] if c['speed'] else []
            cells.append(f"{NAMES[c['speed']]}, {c['app']:.0f} %" + ('' if c['heard'] else ' \\* \u2020' if c['flat'] else ' \\*') if c['speed'] else '**does not keep up**')
        own = next((r['own'] for l in by[f].values() for r in l if r['own']), ''); votes = [c['speed'] for c in picks]
        launch.append([f, 'any', max(set(votes), key=lambda s: (votes.count(s), SPEEDS.index(s))) if votes else 'none', 'heard' if any(c['heard'] for c in picks) else 'figures', str(len(picks)), '', 'as set up now: ' + NAMES.get(own, 'not said')]); wide.append([f, *cells])
        full = [r for l in by[f].values() for r in l if r['speed'] == 'full' and r['state'] in ('fine', 'too much') and r['seconds'] >= 12]
        if full:
            rests = [r for r in full if r['rest'] > 5]; w = high([r['mips_high'] for r in rests]) if rests else None
            weakest = [m for m in reversed(models) if any(r['model'] == m and r['state'] == 'fine' for r in full)]
            need.append([f, f'{w:.0f}' if w is not None else 'never rests', f"{med(r['sound'] for r in full):.0f} %", f"{max(r['memory'] for r in full):.0f}" if max(r['memory'] for r in full) else '', called(weakest[0]) if weakest else 'none yet'])
        for l in by[f].values():
            for r in l:
                if r['state'] in ('fault', 'ended the app', 'too much') or r['heard'] & BAD or r['note']: wrong.append([f, called(r['model']), NAMES.get(r['speed'], r['speed']), r['state'] if r['state'] != 'fine' else ', '.join(sorted(r['heard'])), r['note'], r['file']])
    open(out + '/launch.tsv', 'w').write('\n'.join('\t'.join(r) for r in [['folder', 'model', 'speed', 'basis', 'speeds_tried', 'app_percent', 'why']] + launch) + '\n')
    used = [r for r in runs if r['state'] == 'fine']
    open(out + '/BASELINES.md', 'w').write(f"""# Baselines: {len(by)} programs, {len(models)} device model{'s' * (len(models) != 1)}

{len(runs)} runs, {len(used)} of them good to go by, {sum(1 for r in runs if r['heard'] - {'unsure'})} judged by a person. Made by `scripts/baselines.py`.

## Devices

Processor: million DOS instructions a second, mixing sound; synth: times real time; the parts in milliseconds, less is better; after 90 s: what is left of its speed.

{table(head, [[called(r[0])] + r[1:] for r in rows])}
## Launch options by program and model

The speed that keeps up and costs least, and the whole app's share of one core with it. \\* by figures only: nobody has listened to it. \u2020 it took the whole processor and never rested: some programs always do, and one that cannot keep up looks
the same, for the system's sound goes on when the program's own falls behind. Listen to these first, or see whether a slower speed does as well.

{table(['program'] + [called(m) for m in models], wide)}
## What each program needs

At full speed: the most million instructions a second it used when it rests between (its real need; compare with a device's processor), the sound thread's share, the app's memory in MB, and the slowest model that kept up.

{table(['program', 'needs', 'sound thread', 'memory', 'slowest model that keeps up'], need)}
## What went wrong

{table(['program', 'model', 'speed', 'what', 'note', 'report'], wrong) if wrong else 'Nothing.'}
""")
    print(f"{len(runs)} runs, {len(by)} programs, {len(models)} device model{'s' * (len(models) != 1)}: {out}/BASELINES.md")
if __name__ == '__main__': os.chdir(os.getcwd()); main(sys.argv[1:])
