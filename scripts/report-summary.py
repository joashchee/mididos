"""One report of the app in a few lines. python3 scripts/report-summary.py REPORT.txt"""
import statistics as st, sys
lines = open(sys.argv[1], encoding='utf-8').read().splitlines()
names = next(l for l in lines if l.startswith('second\t')).split('\t')
rows = [dict(zip(names, map(float, l.split('\t')))) for l in lines if l[:1].isdigit() and l.count('\t') == len(names) - 1]
print('\n'.join(l for l in lines if '=' in l and not l.startswith('#')))
if not rows: sys.exit('no figures')
print(f'{len(rows)} seconds; middle and highest, the first 5 seconds left out:')
r = rows[5:] or rows
for n in ('load', 'sound', 'app', 'mips', 'pictures'):
    if n in names: print(f'  {n:9}{st.median(x[n] for x in r):6.0f}{max(x[n] for x in r):6.0f}')
print(f"  late {sum(x['late'] for x in rows):.0f}, gaps {sum(x['gaps'] for x in rows):.0f}, longest sound block {max(x['sound_longest_ms'] for x in rows):.2f} ms")
for n, words in (('heat', 'nominal fair serious critical'.split()), ('power', 'unknown battery charging full'.split()), ('battery', None)):
    if n not in names: continue
    last, out = None, []
    for x in rows:
        if x[n] != last: last = x[n]; out.append(f"{words[int(last)] if words else int(last)} from {x['second']:.0f} s")
    print(f'  {n}: ' + ', '.join(out))
