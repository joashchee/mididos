// Checks osk.h (the DOS runtime's on-screen keyboard logic) with a stand-in keyboard.h. Exits non-zero on the first wrong answer.
#include <cstdio>
#include <cstdlib>
#include "osk.h"
using namespace r3osk;
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL %s\n", what); fails++; } else { std::printf("ok   %s\n", what); } } while (0)

static bool press(Osk& o, Act a, Press& p) { return o.act(a, p); }
static void go(Osk& o, int row, int col) { o.row = row; o.col = col; }

int main()
{
	Osk o;
	Press p;
	CHECK(!o.open, "starts closed");
	o.toggle();
	CHECK(o.open && o.dirty && o.layer == 0 && o.row == 0 && o.col == 0, "R3 opens it on the first key, to be drawn");
	// moving wraps
	press(o, Act::Left, p);  CHECK(o.col == Cols - 1, "left from the first column wraps to the last");
	press(o, Act::Right, p); CHECK(o.col == 0, "right wraps back");
	press(o, Act::Up, p);    CHECK(o.row == Rows - 1, "up from the first row wraps to the last");
	press(o, Act::Down, p);  CHECK(o.row == 0, "down wraps back");
	press(o, Act::End, p);   CHECK(o.col == Cols - 1, "Home/End: end is the last column");
	press(o, Act::Home, p);  CHECK(o.col == 0, "home is the first column");
	press(o, Act::PageDown, p); CHECK(o.row == Rows - 1, "page down is the last row");
	press(o, Act::PageUp, p);   CHECK(o.row == 0, "page up is the first row");
	// typing: abc layer
	go(o, 1, 0);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_q && !p.shift && !p.ctrl && !p.alt, "q types q");
	go(o, 0, 9);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_0 && !p.shift, "0 types 0");
	go(o, 4, 0);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_BACKSLASH && !p.shift, "backslash types the backslash key (DOS paths)");
	go(o, 4, 7);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_SEMICOLON && p.shift, "colon is Shift+semicolon (C:)");
	// ABC layer
	press(o, Act::Layer, p); CHECK(o.layer == 1, "Y changes to the capitals");
	go(o, 1, 0);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_q && p.shift, "Q is Shift+q");
	// #+= layer
	press(o, Act::Layer, p); CHECK(o.layer == 2, "then the symbols");
	go(o, 0, 0);
	CHECK(press(o, Act::Type, p) && p.key == RETROK_1 && p.shift, "! is Shift+1");
	go(o, 3, 5);
	CHECK(!press(o, Act::Type, p), "a blank key sends nothing");
	// fn layer
	press(o, Act::Layer, p); CHECK(o.layer == 3, "then the function keys");
	go(o, 0, 9); CHECK(press(o, Act::Type, p) && p.key == RETROK_F10, "F10");
	go(o, 1, 6); CHECK(press(o, Act::Type, p) && p.key == RETROK_PAGEUP, "Page up");
	go(o, 2, 1); CHECK(press(o, Act::Type, p) && p.key == RETROK_DOWN, "the down arrow");
	go(o, 4, 4); CHECK(!press(o, Act::Type, p), "an empty fn key sends nothing");
	press(o, Act::Layer, p); CHECK(o.layer == 0, "the layers turn round to abc");
	// last row
	go(o, 5, 0); CHECK(press(o, Act::Type, p) && p.key == RETROK_ESCAPE, "Esc");
	go(o, 5, 1); CHECK(press(o, Act::Type, p) && p.key == RETROK_TAB, "Tab");
	go(o, 5, 5); CHECK(press(o, Act::Type, p) && p.key == RETROK_SPACE, "Space");
	go(o, 5, 6); CHECK(press(o, Act::Type, p) && p.key == RETROK_SPACE, "Space again");
	go(o, 5, 8); CHECK(press(o, Act::Type, p) && p.key == RETROK_RETURN, "Enter");
	// one-shot modifiers
	go(o, 5, 3); CHECK(!press(o, Act::Type, p) && o.alt, "Alt is held for the next key");
	go(o, 1, 0); CHECK(press(o, Act::Type, p) && p.key == RETROK_q && p.alt && !o.alt, "the next key goes with Alt, then Alt is let go");
	CHECK(press(o, Act::Type, p) && !p.alt, "and the one after does not");
	go(o, 5, 2); press(o, Act::Type, p);
	go(o, 5, 4); press(o, Act::Type, p);
	go(o, 2, 2); CHECK(press(o, Act::Type, p) && p.key == RETROK_d && p.ctrl && p.shift, "Ctl and Sft together with the next key");
	go(o, 5, 2); press(o, Act::Type, p); press(o, Act::Type, p); CHECK(!o.ctrl, "pressing Ctl again cancels it");
	// pad buttons that do not move
	CHECK(press(o, Act::Delete, p) && p.key == RETROK_BACKSPACE, "X is Backspace");
	CHECK(press(o, Act::Enter, p) && p.key == RETROK_RETURN, "Start is Enter");
	CHECK(!o.top, "shown at the bottom");
	press(o, Act::Move, p); CHECK(o.top, "Select moves it to the top");
	press(o, Act::Move, p); CHECK(!o.top, "and back");
	// closing and reopening forget held modifiers
	go(o, 5, 3); press(o, Act::Type, p);
	press(o, Act::Close, p); CHECK(!o.open && !o.alt, "B closes it and drops held modifiers");
	o.toggle(); o.toggle(); CHECK(!o.open, "R3 toggles");
	// every typeable key of the abc and ABC layers is reachable and sends a key
	int typeable = 0;
	for (int l = 0; l < 3; l++) for (int r = 0; r < 5; r++) for (int c = 0; c < Cols; c++) {
		const Cell k = cell_at(l, r, c);
		if (k.kind == Cell::Key) { typeable++; if (k.key == NoKey) { std::printf("FAIL key without code l%d r%d c%d\n", l, r, c); fails++; } }
	}
	CHECK(typeable > 100, "the three typing layers have more than 100 keys, each with a code");
	// pick mode: the Keymap page chooses a key for a button
	Osk q;
	q.toggle(); q.pick = true;
	go(q, 1, 0); CHECK(!press(q, Act::Type, p) && q.has_chosen && q.chosen.kind == Cell::Key && q.chosen.key == RETROK_q, "pick: A chooses the key and sends nothing");
	q.has_chosen = false;
	go(q, 5, 2); press(q, Act::Type, p); CHECK(q.has_chosen && q.chosen.kind == Cell::Ctrl && q.chosen.key == RETROK_LCTRL && !q.ctrl, "pick: Ctl is a choosable key, not a held modifier");
	q.has_chosen = false;
	press(q, Act::Layer, p); press(q, Act::Layer, p); press(q, Act::Layer, p);
	go(q, 3, 1); press(q, Act::Type, p); CHECK(q.has_chosen && q.chosen.kind == Cell::Mouse && q.chosen.mouse == 1, "pick: the fn layer has the mouse's right button");
	q.has_chosen = false;
	go(q, 3, 3); press(q, Act::Type, p); CHECK(q.has_chosen && q.chosen.kind == Cell::Nothing, "pick: and a 'nothing' cell");
	q.has_chosen = false;
	go(q, 3, 5); press(q, Act::Type, p); CHECK(!q.has_chosen, "pick: a blank cell chooses nothing");
	CHECK(!press(q, Act::Delete, p) && !press(q, Act::Enter, p), "pick: X and Start send no keys");
	press(q, Act::Close, p); CHECK(!q.open && !q.pick && !q.has_chosen, "pick: closing ends the pick");
	Osk t; t.toggle(); t.layer = 3; go(t, 3, 1);
	CHECK(!press(t, Act::Type, p) && cell_at(3, 3, 1).kind == Cell::Blank, "typing: the mouse cells are blank and send nothing");
	std::printf("%s\n", fails ? "FAILED" : "all passed");
	return fails ? 1 : 0;
}
