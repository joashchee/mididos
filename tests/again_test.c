// Machine after machine in one process, as the app has them: nothing of one may be left in the next. Arguments: the folder with the test programs, a folder for D:.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "bench.h"
#include "machine.h"
static void name(void *user, const char *host, const char *dos) { (void)host; if (!strcmp(dos, "ÜBÉR.COM") || !strcmp(dos, "ÑANDú")) ++*(int *)user; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
    static const char *const programs[] = {"C:\\BASICS.COM", "C:\\DIVIDE.COM", "C:\\MIDI.COM", "C:\\CRASH.COM", "C:\\OVER.COM"};
    int failed = 0; Bench b;
    if (argc != 3) return 2;
    for (int i = 0; i < 25; i++) {
        if (i % 8 == 0 && !bench_run(argv[2], &b)) { printf("FAIL the measurement, run %d\n", i); failed++; }
        MachineSetup s = { .drive_c = argv[1], .drive_d = argv[2], .synth = i & 1 };
        Machine *m = machine_new(&s); double t = now(); bool more = true;
        if (!machine_start(m, programs[i % 5], "")) { printf("FAIL %s does not start, run %d\n", programs[i % 5], i); failed++; more = false; }
        while (more && now() - t < 5) more = machine_run(m);
        if (more || machine_exit_code(m) != (i % 5 >= 3 ? 255 : 0) || machine_crashed(m) != (i % 5 == 3) || machine_divided(m) != (i % 5 == 4)) { printf("FAIL %s, run %d: %s %d\n", programs[i % 5], i, more ? "stuck" : "exit code", machine_exit_code(m)); failed++; }
        machine_free(m);
    }
    int seen = 0; char folder[1024]; snprintf(folder, sizeof folder, "%s/../names83", argv[1]); machine_names(folder, name, &seen);      // for the app: in UTF-8
    if (seen != 2 || !machine_letters("É ß") || machine_letters("日")) { printf("FAIL the names for the app: %d\n", seen); failed++; }
    return failed != 0;
}
