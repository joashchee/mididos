"""Writes engine/bench_com.h from the assembled tests/programs/bench.asm. bench-com.py BENCH.COM > engine/bench_com.h"""
import sys
b = open(sys.argv[1], 'rb').read()
print('// Made of tests/programs/bench.asm by scripts/bench-com.py; tests/run.sh sees that it still is.\nstatic const unsigned char BENCH_COM[] = {')
for i in range(0, len(b), 20): print('    ' + ', '.join(map(str, b[i:i + 20])) + ',')
print('};')
