// SPDX-License-Identifier: GPL-2.0-or-later
// Archives made by the DOS programs themselves (tests/archives/files), each unpacked whole; then the same with bytes changed and cut short: refused or not, never a crash
// (tests/test_archives.sh builds this with the sanitizers). Arguments: how many times to damage each, then the archives.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unpack.h"
static uint32_t seed = 1, most = ~0u;                    // most: larger files are passed over, for a damaged size may be anything
static uint32_t dice(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }
static int all(const uint8_t *d, size_t n, const char **why, int *files) {      // files that are good; the first complaint
    int good = 0; Unpack *u = unpack_open(d, n, why); *files = 0; if (!u) return 0;
    *files = unpack_count(u);
    for (int i = 0; i < *files; i++) {
        UnpackFile f = unpack_file(u, i); if (f.size > most) continue;
        if (strstr(f.name, "..") || f.name[0] == '/' || strchr(f.name, '\\') || strchr(f.name, ':')) { printf("FAIL a name that leads out: %s\n", f.name); exit(1); }
        uint8_t *o = malloc(f.size ? f.size : 1); const char *w = unpack_read(u, i, o); if (!w) good++; else if (!*why) *why = w;
        free(o);
    }
    unpack_free(u); return good;
}
int main(int argc, char **argv) {
    int failed = 0, times = atoi(argv[1]); long opened = 0;
    for (int a = 2; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); rewind(f); uint8_t *d = malloc(n); if (fread(d, 1, n, f) != n) return 2;
        fclose(f); const char *why = NULL; int files, good = all(d, n, &why, &files);
        if (!files || good != files || why) { printf("FAIL %s: %d of %d files, %s\n", argv[a], good, files, why ? why : ""); failed = 1; }
        most = 1 << 22;
        for (int t = 0; t < times; t++) {
            size_t m = t % 4 == 3 ? dice((uint32_t)n) + 1 : n; uint8_t *c = malloc(m); memcpy(c, d, m);        // its own size, so that one byte too far is seen
            for (int k = 1 + (int)dice(4); k--;) c[t % 2 ? dice((uint32_t)(m < 200 ? m : 200)) : dice((uint32_t)m)] = (uint8_t)dice(256);
            why = NULL; all(c, m, &why, &files); opened += files > 0; free(c);
        }
        most = ~0u; free(d);
    }
    if (!failed) printf("%d archives, %ld damaged ones looked into\n", argc - 2, opened);
    return failed;
}
