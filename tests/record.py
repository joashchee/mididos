"""make FILE: ten seconds of a 1000 Hz and a 3000 Hz tone at 48000. check FOLDER: that is what the program recorded, clean, with no break."""
import array, cmath, math, os, sys
if sys.argv[1] == 'make':
    array.array('h', (round(8000 * math.sin(2 * math.pi * 1000 * i / 48000) + 4000 * math.sin(2 * math.pi * 3000 * i / 48000)) for i in range(480000))).tofile(open(sys.argv[2], 'wb')); sys.exit()
def fit(x, rate, hz):                                   # the tones taken out by least squares over a window of whole periods: their sizes, and what is left
    n = len(x); left = [float(v) for v in x]; size = []
    for _ in range(3):
        for k, f in enumerate(hz):
            z = sum(v * cmath.exp(-2j * math.pi * f * i / rate) for i, v in enumerate(left)) * 2 / n
            left = [v - (z * cmath.exp(2j * math.pi * f * i / rate)).real for i, v in enumerate(left)]
            size.append(z) if len(size) <= k else size.__setitem__(k, size[k] + z)
    return [abs(z) for z in size], math.sqrt(sum(v * v for v in left) / n)
def look(name, x, rate, scale, noise, at_least):
    first = next((i for i, v in enumerate(x) if abs(v) > 1), len(x)); x = x[first + 200:]
    if len(x) < at_least: sys.exit(f'FAIL {name}: only {len(x)} of its samples have sound')
    worst = 0
    for i in range(0, len(x) - 2205, 2205):
        (a, b), left = fit(x[i:i + 2205], rate, (1000, 3000)); worst = max(worst, left)
        if abs(a * scale / 8000 - 1) > .02 or abs(b * scale / 4000 - 1) > .03 or left * scale > noise: sys.exit(f'FAIL {name}: at {i}: {a * scale:.0f} and {b * scale:.0f}, {left * scale:.1f} left over')
    print(f'{name}: {len(x)} samples, {20 * math.log10(8000 / math.sqrt(2) / (worst * scale)):.0f} dB')
f = lambda n: open(os.path.join(sys.argv[2], n), 'rb').read()
a = array.array('h'); a.frombytes(f('R16.RAW')); look('16 bits at 44100', a, 44100, 1, 3, 15000)
look('8 bits at 22222', [v - 128 for v in f('R8.RAW')], 1e6 / 45, 256, 160, 22000)
one = f('R1.RAW'); print('single:', min(one), max(one))
if max(one) - min(one) < 40: sys.exit('FAIL single samples')
