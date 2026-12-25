"""Takes the measurements in the app's reports (build/reports, or the folders named) into bench/devices.tsv: the best of each model, for this version of the
measurement. A run on a hot device is passed over."""
import glob, os, re, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
F = 'bench/devices.tsv'; lines = open(F).read().splitlines(); head = [l for l in lines if l.startswith('#')]; best = {l.split('\t')[0]: l.split('\t') for l in lines if l and not l.startswith('#')}
version = re.search(r'BENCH_VERSION (\d+)', open('engine/bench.h').read())[1]
for d in sys.argv[1:] or ['build/reports']:
    for f in sorted(glob.glob(d + '/**/*.txt', recursive=True)):
        t = open(f, encoding='utf-8', errors='replace').read()
        m = re.search(r'^device=(\S+)$', t, re.M); b = re.search(r'^bench=(\d+) processor=([\d.]+) synth=([\d.]+) heat=(\d)', t, re.M); day = re.search(r'(\d{4}-\d\d-\d\d)', os.path.basename(f))
        if not (m and b and day) or b[1] != version or int(b[4]) > 1: continue
        if m[1] not in best or float(b[2]) > float(best[m[1]][1]): best[m[1]] = [m[1], b[2], b[3], day[1]]
open(F, 'w').write('\n'.join(head + ['\t'.join(best[k]) for k in sorted(best)]) + '\n'); print(len(best), 'devices in', F)
