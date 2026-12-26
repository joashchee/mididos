// How fast this device is: the processor in millions of instructions a second, mixing sixteen voices; and the synthesizer, in how many times
// real time it plays 32 notes. About two seconds; any thread, while no machine runs.
#pragma once
#include <stdbool.h>
#define BENCH_VERSION 1                    // another number when a change makes old results wrong
typedef struct { double mips, synth; } Bench;
bool bench_run(const char *folder, Bench *result);     // folder: a place for one small file
// More, for the testing build. One kind of work at a time (tests/programs/parts.asm): the milliseconds of processor time it takes, the best of three; less than 0 when it failed.
enum { BENCH_PARTS = 6 };
extern const char *const bench_part_names[BENCH_PARTS];
double bench_part(const char *folder, int part);       // 0 to 5
// The mixing of bench_run for as long as is asked: `each` is told once a second, of a second of processor time and of real time, and ends it with false. For what heat does.
bool bench_long(const char *folder, int seconds, bool (*each)(void *user, int second, double mips, double real), void *user);
