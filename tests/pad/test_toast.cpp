// Checks toast.h (the system's notices over the picture): history skipped, info 3 s, an error until a press that is used up, one at a time.
#include <cstdio>
#include <string>
#include "toast.h"
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL %s\n", what); fails++; } else { std::printf("ok   %s\n", what); } } while (0)

int main()
{
	using mmtoast::Toasts;
	const std::string old = "100\tinfo\tHeadphones in\n150\terror\tData card removed\n";
	{
		const auto lines = mmtoast::parse(old + "bad line\n7\tloud\tx\n\tinfo\tno number\n200\tinfo\t\n201\tinfo\tUSB in \r\n");
		CHECK(lines.size() == 3 && lines[0].number == 100 && !lines[0].error && lines[1].error && lines[1].text == "Data card removed", "parse: good lines kept, bad ones left out");
		CHECK(lines[2].number == 201 && lines[2].text == "USB in", "parse: trailing space and carriage return trimmed");
	}
	Toasts t;
	t.prime(old);
	CHECK(!t.feed(old, 1000) && !t.showing(), "history is not shown");
	CHECK(t.feed(old + "160\tinfo\tUSB headset\n", 2000) && t.showing() && t.current().text == "USB headset", "a newer line shows");
	CHECK(!t.feed(old + "160\tinfo\tUSB headset\n", 2500) && t.showing(), "the same lines again change nothing");
	CHECK(!t.tick(4999) && t.showing(), "an info notice is still there just before 3 s");
	CHECK(t.tick(5000) && !t.showing(), "an info notice ends at 3 s");
	CHECK(!t.dismiss(5100), "a press with nothing showing is not used up");
	const std::string more = old + "160\tinfo\tUSB headset\n170\terror\tBattery low\n171\tinfo\tCharger in\n";
	CHECK(t.feed(more, 6000) && t.current().error && t.current().text == "Battery low", "an error shows");
	CHECK(!t.tick(60000) && t.showing() && t.current().error, "an error stays");
	CHECK(t.dismiss(61000) && t.showing() && t.current().text == "Charger in", "a press dismisses it, is used up, and the next one shows");
	CHECK(!t.dismiss(61100) && t.showing(), "a press does not dismiss an info notice");
	CHECK(t.tick(64000) && !t.showing(), "that one ends too");
	// a rewritten file (the system keeps the last few) with the same numbers adds nothing
	CHECK(!t.feed("170\terror\tBattery low\n171\tinfo\tCharger in\n", 70000) && !t.showing(), "an older line seen again is not new");
	// a clock that wraps does not stick a notice
	Toasts w;
	w.prime("");
	CHECK(w.feed("1\tinfo\ta\n", 0xfffffff0u) && w.showing(), "shows near the wrap");
	CHECK(w.tick(0xfffffff0u + 3000u) && !w.showing(), "ends across the wrap");
	// many at once: the waiting list is bounded
	Toasts m;
	m.prime("");
	std::string flood;
	for (int i = 1; i <= 30; i++) flood += std::to_string(i) + "\tinfo\tn" + std::to_string(i) + "\n";
	m.feed(flood, 0);
	int shown = 0;
	for (uint32_t now = 0; m.showing() && shown < 100; now += 3000) { shown++; m.tick(now + 3000); }
	CHECK(shown == 8, "a flood shows the first eight only");
	std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails ? 1 : 0;
}
