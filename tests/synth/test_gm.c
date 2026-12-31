/* What a General MIDI sequencer expects of a synthesizer, checked on Neumetik MIDI's own instruments, or on a sound bank, through its C calls:
 *   test_gm [BANK.sf2]
 * Each check sends MIDI bytes and measures the rendered sound: its loudness, its pitch, its left and right. A FAIL is a finding about the
 * synthesizer, not necessarily a fault in this test. Says nothing about how it sounds.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct NmidiSynth NmidiSynth;
NmidiSynth *nmidi_new(uint32_t rate);
void nmidi_free(NmidiSynth *);
void nmidi_bytes(NmidiSynth *, const uint8_t *, size_t);
void nmidi_silence(NmidiSynth *);
void nmidi_render(NmidiSynth *, float *l, float *r, size_t frames);
typedef struct NmidiBank NmidiBank;
NmidiBank *nmidi_bank_load(const char *path);
void nmidi_set_bank(NmidiSynth *, NmidiBank *);   /* takes the bank, so each new synthesizer reads it again */

#define RATE 48000
#define MAXF (RATE * 4)
static NmidiSynth *s;
static const char *bank_path;
static int failed;
static float L[MAXF], R[MAXF];

static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) failed = 1; }
static void send(const char *hex)   /* "90 3c 64" */
{
	uint8_t b[512]; size_t n = 0;
	for (const char *p = hex; *p;) { while (*p == ' ') p++; if (!*p) break; b[n++] = (uint8_t)strtol(p, (char **)&p, 16); }
	nmidi_bytes(s, b, n);
}
static void fresh(void)
{
	if (s) nmidi_free(s);
	s = nmidi_new(RATE);
	if (bank_path) {
		NmidiBank *b = nmidi_bank_load(bank_path);
		if (!b) { printf("FAIL the bank %s is read\n", bank_path); exit(1); }
		nmidi_set_bank(s, b);
	}
	send("f0 7e 7f 09 01 f7");   /* GM System On */
}
/* renders `ms` and returns the peak; the sound is left in L and R */
static size_t got;
static float peak(float *a, size_t from, size_t to) { float m = 0; for (size_t i = from; i < to; i++) if (fabsf(a[i]) > m) m = fabsf(a[i]); return m; }
static float render(int ms) { got = (size_t)ms * RATE / 1000; nmidi_render(s, L, R, got); float a = peak(L, 0, got), b = peak(R, 0, got); return a > b ? a : b; }
static float rms(float *a, size_t from, size_t to) { double t = 0; for (size_t i = from; i < to; i++) t += (double)a[i] * a[i]; return (float)sqrt(t / (double)(to - from)); }
/* the pitch of what was rendered from `from` (frames) for 8192 frames, by autocorrelation, in Hz; 0 if there is none */
static double pitch(size_t from)
{
	const size_t n = 8192; static float m[8192];
	if (from + n > got) return 0;
	for (size_t i = 0; i < n; i++) m[i] = L[from + i] + R[from + i];
	double best = 0; int bl = 0; static double c[RATE / 60 + 2];
	for (int lag = 20; lag < RATE / 60; lag++) {
		double t = 0, a = 0, b = 0;
		for (size_t i = 0; i + lag < n; i++) { t += (double)m[i] * m[i + lag]; a += (double)m[i] * m[i]; b += (double)m[i + lag] * m[i + lag]; }
		c[lag] = t / sqrt(a * b + 1e-12);
		if (c[lag] > best) { best = c[lag]; bl = lag; }
	}
	if (best < 0.5 || bl <= 20) return 0;
	/* the first strong peak, not a multiple of it */
	for (int lag = 20; lag < bl; lag++) if (c[lag] > best * 0.9 && c[lag] >= c[lag - 1] && c[lag] >= c[lag + 1]) { bl = lag; break; }
	const double y0 = c[bl - 1], y1 = c[bl], y2 = c[bl + 1], d = (y0 - 2 * y1 + y2), shift = d != 0 ? 0.5 * (y0 - y2) / d : 0;
	return RATE / (bl + shift);
}
static int near(double a, double b, double pct) { return b > 0 && fabs(a - b) / b * 100 < pct; }

/* how far what was rendered last is from `a`, against how loud it is: 0 is the same sound */
static double unlike(const float *a) { double d = 0, t = 0; for (size_t i = 0; i < got; i++) { d += fabs(a[i] - L[i]); t += fabs(a[i]) + fabs(L[i]); } return t > 0 ? d / t : 0; }
#define GS_RESET "f0 41 10 42 12 40 00 7f 00 41 f7 "
/* drum kits by program change on channel 10, and variations by bank select, after a GS reset */
static void kits_and_banks(void)
{
	static const struct { int program; const char *name; } KIT[] = { { 8, "Room" }, { 16, "Power" }, { 24, "Electronic" }, { 25, "TR-808" }, { 32, "Jazz" }, { 40, "Brush" }, { 48, "Orchestra" } };
	static float A[MAXF]; char what[160], m[200];
	static const char hits[] = "99 24 64 26 64 2d 64 2a 64";   /* kick, snare, tom, closed hi-hat */
	fresh(); send(GS_RESET "c9 00"); send(hits); render(300); memcpy(A, L, got * sizeof(float));
	fresh(); send(GS_RESET "c9 00"); send(hits); render(300);
	check("the same notes twice are the same sound (the comparisons below rest on it)", unlike(A) < 0.001);
	for (size_t i = 0; i < sizeof KIT / sizeof *KIT; i++) {
		fresh(); snprintf(m, sizeof m, GS_RESET "c9 %x", KIT[i].program); send(m); send(hits);
		const float p = render(300); const double u = unlike(A);
		snprintf(what, sizeof what, "drum kit %d (%s) sounds, and not as the standard kit (peak %.3f, unlike %.2f)", KIT[i].program + 1, KIT[i].name, p, u);
		check(what, p > 0.01f && u > 0.05);
	}
	fresh(); send(GS_RESET "c0 18 90 3c 64"); render(400); memcpy(A, L, got * sizeof(float));
	fresh(); send(GS_RESET "b0 00 08 20 00 c0 18 90 3c 64"); float p = render(400);
	snprintf(what, sizeof what, "bank select 8, program 25 is the ukulele, not the nylon guitar (peak %.3f, unlike %.2f)", p, unlike(A)); check(what, p > 0.01f && unlike(A) > 0.05);
	fresh(); send(GS_RESET "b0 00 08 20 00 90 3c 64"); render(400); memcpy(A, L, got * sizeof(float));
	fresh(); send(GS_RESET "90 3c 64"); render(400);
	check("bank select alone changes nothing before a program change", unlike(A) < 0.001);
	fresh(); send(GS_RESET "c0 38 90 3c 64"); render(400); memcpy(A, L, got * sizeof(float));
	fresh(); send(GS_RESET "b0 00 07 20 00 c0 38 90 3c 64"); p = render(400);
	check("a variation nobody has plays the plain instrument", p > 0.01f && unlike(A) < 0.001);
	fresh(); send(GS_RESET "c9 05"); send(hits);
	check("a drum kit GS does not have still sounds", render(300) > 0.01f);
}

int main(int argc, char **argv)
{
	if (argc > 1) bank_path = argv[1];
	char what[160];
	/* sound on every channel; channel 10 (index 9) is the drums */
	fresh();
	for (int ch = 0; ch < 16; ch++) {
		fresh();
		char m[64]; snprintf(m, sizeof m, "%x 3c 64", 0x90 | ch);
		if (ch == 9) snprintf(m, sizeof m, "99 26 64");
		send(m);
		const float p = render(300);
		snprintf(what, sizeof what, "channel %d sounds%s", ch + 1, ch == 9 ? " (drums, key 38)" : "");
		check(what, p > 0.01f);
	}
	/* pitch and the program */
	fresh(); send("c0 50 90 45 64"); render(500);
	const double a4 = pitch(RATE / 4);
	snprintf(what, sizeof what, "A4 on a lead sound is 440 Hz (measured %.1f)", a4); check(what, near(a4, 440, 1.5));
	fresh(); send("c0 50 90 39 64"); render(500);
	const double a3 = pitch(RATE / 4);
	snprintf(what, sizeof what, "A3 is 220 Hz (measured %.1f)", a3); check(what, near(a3, 220, 1.5));
	/* pitch bend: default range 2 semitones up, full */
	fresh(); send("c0 50 90 45 64 e0 7f 7f"); render(500);
	double up = pitch(RATE / 4);
	snprintf(what, sizeof what, "full pitch bend up is 2 semitones by default (%.1f Hz, wanted 493.9)", up); check(what, near(up, 493.88, 1.5));
	fresh(); send("c0 50 b0 65 00 64 00 06 0c 26 00 90 45 64 e0 7f 7f"); render(500);   /* RPN 0: bend range 12 */
	up = pitch(RATE / 4);
	snprintf(what, sizeof what, "RPN 0 sets the bend range: 12 semitones up is 880 Hz (%.1f)", up); check(what, near(up, 880, 2));
	fresh(); send("c0 50 b0 65 00 64 00 06 0c 90 45 64"); send("f0 7e 7f 09 01 f7 90 45 64 e0 7f 7f"); render(500);
	up = pitch(RATE / 4);
	snprintf(what, sizeof what, "GM System On puts the bend range back to 2 (%.1f Hz)", up); check(what, near(up, 493.88, 1.5));
	fresh(); send("c0 50 b0 65 00 64 01 06 40 90 45 64"); render(500);   /* RPN 1 fine tune: MSB 0x40 is centre */
	const double centre = pitch(RATE / 4);
	check("fine tuning at its centre leaves the pitch", near(centre, 440, 1.5));
	/* a program change changes the sound */
	fresh(); send("c0 00 90 3c 64"); render(400); static float A[MAXF]; memcpy(A, L, got * sizeof(float));
	fresh(); send("c0 28 90 3c 64"); render(400); double d = 0; for (size_t i = 0; i < got; i++) d += fabs(A[i] - L[i]);
	check("program 1 and program 41 on the same note do not sound alike", d / got > 0.001);
	/* note off, velocity 0 as note off, release */
	fresh(); send("90 3c 64"); render(300); send("80 3c 40"); render(2500);
	check("a note off lets the note die away", render(200) < 0.01f);
	fresh(); send("90 3c 64"); render(300); send("90 3c 00"); render(2500);
	check("a note on with velocity 0 is a note off", render(200) < 0.01f);
	fresh(); send("c0 50 90 3c 64"); render(300); render(2500);          /* a lead sound does not die away by itself; a piano does */
	check("a held note keeps sounding", render(200) > 0.01f);
	/* controllers */
	fresh(); send("b0 07 00 90 3c 64"); check("volume (CC 7) 0 is silent", render(300) < 0.002f);
	fresh(); send("b0 0b 00 90 3c 64"); check("expression (CC 11) 0 is silent", render(300) < 0.002f);
	fresh(); send("90 3c 64"); const float full = render(300); fresh(); send("b0 07 40 90 3c 64"); const float half = render(300);
	snprintf(what, sizeof what, "volume 64 is quieter than 127 (%.3f against %.3f)", half, full); check(what, half < full * 0.8f && half > full * 0.1f);
	/* on a trumpet, one sample in the middle: a bank's stereo instrument (Fluid's piano) has a sample at each side, and the far one only comes to the middle */
	fresh(); send("c0 38 b0 0a 00 90 3c 64"); render(300);
	snprintf(what, sizeof what, "pan hard left: the right side is far quieter (%.3f left, %.3f right)", rms(L, 0, got), rms(R, 0, got));
	check(what, rms(R, 0, got) < rms(L, 0, got) * 0.2f);
	fresh(); send("c0 38 b0 0a 7f 90 3c 64"); render(300);
	check("pan hard right: the left side is far quieter", rms(L, 0, got) < rms(R, 0, got) * 0.2f);
	fresh(); send("b0 0a 00 90 3c 64"); render(300);
	printf("note a piano panned hard left: %.3f left, %.3f right\n", rms(L, 0, got), rms(R, 0, got));
	fresh(); send("90 3c 64"); render(300); send("b0 7b 00"); render(3000);
	check("all notes off (CC 123) lets every note die away", render(200) < 0.01f);
	fresh(); send("c0 50 90 3c 64 90 40 64 90 43 64"); const float chord3 = render(300); send("b0 78 00"); render(150);
	{ const float after = render(100); snprintf(what, sizeof what, "all sound off (CC 120) cuts the sound within 150 ms, leaving only the reverb tail (%.3f from %.3f)", after, chord3); check(what, after < chord3 * 0.25f); }
	fresh(); send("c0 50 90 3c 64 b0 40 7f"); render(300); send("80 3c 40"); render(2500);
	check("sustain (CC 64) holds a released note", render(200) > 0.01f);
	send("b0 40 00"); render(4000);
	check("and letting the pedal up ends it", render(200) < 0.01f);
	fresh(); send("b0 07 00"); send("f0 7e 7f 09 01 f7 90 3c 64");
	check("GM System On sets the volume back", render(300) > 0.01f);
	fresh(); send("b0 07 00"); send("f0 41 10 42 12 40 00 7f 00 41 f7 90 3c 64");
	check("a GS reset sets the volume back", render(300) > 0.01f);
	fresh(); send("90 3c 64"); const float loud = render(300);
	fresh(); send("f0 7f 7f 04 01 00 40 f7 90 3c 64"); const float master = render(300);
	snprintf(what, sizeof what, "SysEx master volume at half is quieter (%.3f against %.3f)", master, loud); check(what, master < loud * 0.8f && master > loud * 0.1f);
	/* drums: different keys, different sounds */
	fresh(); send("99 24 64"); render(300); memcpy(A, L, got * sizeof(float));
	fresh(); send("99 26 64"); render(300); d = 0; for (size_t i = 0; i < got; i++) d += fabs(A[i] - L[i]);
	check("the drum channel: a kick (36) and a snare (38) differ", d / got > 0.001);
	fresh(); send("99 24 64"); const float kick = render(300);
	fresh(); send("99 24 20"); const float soft = render(300);
	check("and a softer hit is quieter", soft < kick * 0.9f);
	/* the byte stream */
	fresh(); send("90 3c 64"); send("3e 64"); render(300);
	check("running status: a second note without its status byte sounds", rms(L, 0, got) > 0.001f);
	fresh(); send("90 f8 3c f8 64 fe"); check("real-time bytes (clock, active sensing) inside a message do not break it", render(300) > 0.01f);
	fresh(); { const char *x[] = { "f0 7e", "7f 09", "01 f7" }; for (int i = 0; i < 3; i++) send(x[i]); } send("90 3c 64");
	check("a SysEx sent in pieces is taken whole", render(300) > 0.01f);
	fresh(); send("f0 43 10 4c 00 00 7e 00 f7 b0 07 40"); send("90 3c 64"); check("an unknown SysEx is passed over, and the next message works", render(300) > 0.01f);
	/* polyphony and level */
	/* MIDIDOS scales the synthesizer by GAIN_OWN (0.866) for its own instruments and by GAIN_BANK (0.874) for a bank (host/linux/synth.c); the limiter after it (host/linux/limiter.h) is not in this test */
	const float gain = bank_path ? 0.874f : 0.866f;
	fresh(); { char m[512] = "90 "; for (int k = 0; k < 10; k++) { char t[16]; snprintf(t, sizeof t, "%x 64 ", 48 + 3 * k); strcat(m, t); } send(m); }
	const float chord = render(400) * gain;
	snprintf(what, sizeof what, "a ten-note chord at velocity 100 stays under full scale as MIDIDOS scales it (%.3f)", chord); check(what, chord > 0.05f && chord <= 1.0f);
	fresh(); { char m[512] = "90 "; for (int k = 0; k < 40; k++) { char t[16]; snprintf(t, sizeof t, "%x 7f ", 36 + k); strcat(m, t); } send(m); }
	printf("note 40 notes at velocity 127 at once peak %.3f of full scale as MIDIDOS scales it, before the limiter\n", render(400) * gain);
	fresh(); for (int c = 0; c < 16; c++) { char m[32]; snprintf(m, sizeof m, "%x 3c 7f", (c == 9 ? 0x99 : 0x90 | c)); send(m); }
	printf("note every channel at velocity 127 at once peaks at %.3f as MIDIDOS scales it, before the limiter\n", render(400) * gain);
	kits_and_banks();
	nmidi_free(s);
	puts(failed ? "some FAILED" : "all passed");
	return failed;
}
