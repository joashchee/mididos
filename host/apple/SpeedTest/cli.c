// SPDX-License-Identifier: GPL-2.0-or-later
// The speed test's runner without the app, to try it on a Mac (tests/test_apple_runner.sh). A thread takes the sound at the
// real rate, as a sound card would.
//   cli CORE CONF SCRATCH_DIR SECONDS_LIMIT [CONF2]     (CONF2: a second run in the same process)
#include "../Runner/runner.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static void *listen_to(void *limit)
{
	static int16_t block[480 * 2];
	struct timespec next;
	clock_gettime(CLOCK_MONOTONIC, &next);
	const long blocks = atol(limit) * 100;
	for (long i = 0; !mm_ended(); i++) {
		mm_read_audio(block, 480);
		// for tests/test_apple_runner.sh: move the mouse two seconds in
		if (i == 200 && getenv("MM_TEST_AT")) mm_send_mouse_at(0.25, 0.75);
		if (i == 200 && getenv("MM_TEST_DRAG")) mm_send_mouse_move(40, 20);
		if (i >= blocks) mm_stop();
		// sleep to an absolute time (macOS has no clock_nanosleep)
		next.tv_nsec += 480 * 1000000000L / mm_sample_rate();
		if (next.tv_nsec >= 1000000000L) { next.tv_sec++; next.tv_nsec -= 1000000000L; }
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		const long us = (next.tv_sec - now.tv_sec) * 1000000L + (next.tv_nsec - now.tv_nsec) / 1000;
		if (us > 0) usleep((useconds_t)us);
	}
	return NULL;
}

static int one_run(char **argv, const char *conf)
{
	char why[300];
	if (!mm_start(argv[1], conf, argv[3], why, sizeof why)) { fprintf(stderr, "%s\n", why); return mm_ended() ? 0 : 1; }
	pthread_t t;
	pthread_create(&t, NULL, listen_to, argv[4]);
	mm_run();
	pthread_join(t, NULL);
	const struct mm_figures f = mm_figures_now();
	printf("ran %.0f s, %.0f %% of one core, %lu frames, %lu sound underruns\n",
	       f.seconds, f.seconds > 0 ? 100 * f.cpu_seconds / f.seconds : 0, f.frames, f.underruns);
	fflush(stdout);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc != 5 && argc != 6) { fprintf(stderr, "usage: cli CORE CONF SCRATCH_DIR SECONDS_LIMIT [CONF2]\n"); return 2; }
	mm_set_direct_mouse(getenv("MM_TEST_AT") != NULL);
	int rc = one_run(argv, argv[2]);
	if (!rc && argc == 6) rc = one_run(argv, argv[5]);
	return rc;
}
