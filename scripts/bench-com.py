"""Writes a header from an assembled program of tests/programs. bench-com.py BENCH.COM > engine/bench_com.h; bench-com.py PARTS.COM parts > engine/parts_com.h"""
import sys
b = open(sys.argv[1], 'rb').read(); n = sys.argv[2] if len(sys.argv) > 2 else 'bench'
print(f'// Made of tests/programs/{n}.asm by scripts/bench-com.py; tests/run.sh sees that it still is.\nstatic const unsigned char {n.upper()}_COM[] = {{')
for i in range(0, len(b), 20): print('    ' + ', '.join(map(str, b[i:i + 20])) + ',')
print('};')
