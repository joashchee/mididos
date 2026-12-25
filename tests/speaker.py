"""1000 Hz for about half a second, then 500 Hz: by the times the sound crosses zero."""
import array, sys
a = array.array('h', open(sys.argv[1], 'rb').read())[::2]
up = [i for i in range(1, len(a)) if a[i - 1] <= 0 < a[i] and max(a[i:i + 20], default=0) > 2000]
rate = [44100 / (b - c) for b, c in zip(up[1:], up)]
one = sum(950 < r < 1050 for r in rate); half = sum(470 < r < 530 for r in rate)
if not (420 < one < 580 and 200 < half < 260): sys.exit(f'FAIL speaker: {one} waves of 1000 Hz, {half} of 500 Hz')
