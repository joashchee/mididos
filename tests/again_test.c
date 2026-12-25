// Machine after machine in one process, as the app has them: nothing of one may be left in the next. Arguments: the folder with the test programs, a folder for D:.
#include <stdio.h>
#include <time.h>
#include "bench.h"
#include "machine.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
    static const char *const programs[] = {"C:\\BASICS.COM", "C:\\DIVIDE.COM", "C:\\MIDI.COM", "C:\\CRASH.COM"};
    int failed = 0; Bench b;
    if (argc != 3) return 2;
    for (int i = 0; i < 24; i++) {
        if (i % 8 == 0 && !bench_run(argv[2], &b)) { printf("FAIL the measurement, run %d\n", i); failed++; }
        MachineSetup s = { .drive_c = argv[1], .drive_d = argv[2], .synth = i & 1 };
        Machine *m = machine_new(&s); double t = now(); bool more = true;
        if (!machine_start(m, programs[i % 4], "")) { printf("FAIL %s does not start, run %d\n", programs[i % 4], i); failed++; more = false; }
        while (more && now() - t < 5) more = machine_run(m);
        if (more || machine_exit_code(m) != (i % 4 == 3 ? 255 : 0) || machine_crashed(m) != (i % 4 == 3)) { printf("FAIL %s, run %d: %s %d\n", programs[i % 4], i, more ? "stuck" : "exit code", machine_exit_code(m)); failed++; }
        machine_free(m);
    }
    return failed != 0;
}
