// How fast this device is: the processor in millions of instructions a second, mixing sixteen voices; and the synthesizer, in how many times
// real time it plays 32 notes. About two seconds; any thread, while no machine runs.
#pragma once
#include <stdbool.h>
#define BENCH_VERSION 1                    // another number when a change makes old results wrong
typedef struct { double mips, synth; } Bench;
bool bench_run(const char *folder, Bench *result);     // folder: a place for one small file
