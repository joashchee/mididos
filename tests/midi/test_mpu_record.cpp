// Tests core/mpu_record.h, recording in the MPU-401's intelligent mode, without the core. SPDX-License-Identifier: GPL-2.0-or-later
#include <stdio.h>
#include <string>
#include "mpu_record.h"
static MididosMpuRecord r; static int failed;
static std::string all(MididosMpuRecord::Fifo &f)
{
	std::string s; unsigned char m[8]; char t[4];
	while (f.next()) { unsigned n = f.get(m); for (unsigned i = 0; i < n; i++) { snprintf(t, sizeof t, "%02X", m[i]); s += t; } s += f.next() ? " " : ""; }
	return s;
}
static void in(std::initializer_list<int> b, unsigned ch = 0xffff) { for (int x : b) r.receive((unsigned char)x, ch); }
static void ticks(int n) { while (n--) r.tick(120); }
static void is(const char *what, const std::string &got, const char *want)
{
	bool ok = got == want; printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) { printf("     got  %s\n     want %s\n", got.c_str(), want); failed = 1; }
}
static void on(std::initializer_list<int> c) { r.reset(); for (int x : c) r.command((unsigned char)x); }
int main()
{
	r.reset(); in({0x90, 60, 100}); is("nothing reaches a program that did not ask", all(r.host), ""); is("nor goes on to MIDI OUT", all(r.thru), "");
	on({0x22}); ticks(10); in({0x90, 60, 100}); ticks(5); in({62, 100}); ticks(3); r.command(0x11);
	is("a recording: times, a status left out by the keyboard, the end's mark", all(r.host), "0A903C64 05903E64 03FC"); is("and it is heard", all(r.thru), "903C64 903E64");
	in({0x90, 60, 0}); ticks(300); r.command(0x11); is("nothing after the end, nor a second end", all(r.host), "");
	on({0x22}); ticks(500); in({0xc3, 7}); is("the time 240 is a message of its own", all(r.host), "F8 F8 14C307");
	on({0x20}); ticks(50); in({0x90, 60, 1}); is("stand-by waits", all(r.host), ""); r.command(0x0a); ticks(2); in({0x90, 61, 1}); is("for a MIDI Start", all(r.host), "02903D01");
	on({0x0a, 0x20}); ticks(4); in({0x90, 60, 1}); is("and does not while music plays (punch in)", all(r.host), "04903C01");
	on({0x20, 0x11}); is("a stand-by that is stopped has its mark", all(r.host), "00FC");
	r.reset(); in({0xc1, 9, 0xc2, 8}, 2); r.command(0x22); is("a program change from before the start is told, on an accepted channel", all(r.host), "00C109");
	on({0x22}); in({0xe0, 1, 2, 0xb0, 7, 9, 0xb0, 64, 127, 0xd0, 5}); is("bends and controllers only when asked for; the pedal always", all(r.host), "00B0407F");
	on({0x87, 0x22}); in({0xe0, 1, 2, 0xb0, 7, 9, 0xd0, 5, 0xb0, 126, 1}); is("asked for", all(r.host), "00E00102 00B00709 00D005");
	on({0x22}); in({0x90, 60, 1, 64, 1, 60, 0, 0xb0, 123, 0}); is("all notes off becomes the notes that are on", all(r.host), "00903C01 00904001 00903C00 00904000");
	on({0x22}); in({0x90, 60, 1, 0x91, 60, 1}, 2); is("only accepted channels", all(r.host), "00913C01");
	on({0x88, 0x22}); in({0x90, 60, 1, 0x91, 60, 1}, 2); is("MIDI THRU off, but for channels not accepted", all(r.thru), "903C01");
	on({0x88, 0x33, 0x22}); in({0x90, 60, 1, 0x91, 60, 1}, 2); is("and for all of them", all(r.thru), "");
	on({0x8b}); in({0x90, 60, 1}); r.command(0x34); in({62, 1}); r.command(0x8a); in({63, 1}); is("data in stop, without and with a time", all(r.host), "903C01 00903E01");
	on({0x8d, 0x22}); r.metro = 24; r.beats = 1; ticks(130); in({0x90, 60, 1}); is("the measure's end", all(r.host), "78F9 0A903C01");
	on({0x22}); in({0x90, 60, 0xf8, 0xfe, 0xfa, 1, 0xf2, 1, 2}); is("clock and sensing between the bytes of a message", all(r.host), "00903C01");
	on({0x38, 0x39}); in({0xfa, 0xf2, 1, 2, 0xf3, 4, 0xf6, 0xf1, 5, 6}); is("system messages, when asked for", all(r.host), "FFFA FFF20102 FFF304 FFF6");
	on({0x97}); in({0xf0, 1, 0xf8, 2, 0xf7, 3}); is("System Exclusive, when asked for", all(r.host), "FFF0 01 02 F7");
	on({0x22}); in({0xf0, 1, 2, 0xf7, 0x90, 60, 1}); is("and not otherwise", all(r.host), "00903C01");
	on({0x22}); for (int i = 0; i < 3000; i++) in({0x90, 60, 100}); std::string s = all(r.host); is("a program that does not read loses whole messages", s.substr(s.size() - 8), "00903C64");
	return failed;
}
