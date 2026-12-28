// Checks keymap.h (the DOS runtime's keymap: the built-in map, a program folder's file, the person's own file) with a stand-in keyboard.h.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "keymap.h"
using namespace r3map;
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL %s\n", what); fails++; } else { std::printf("ok   %s\n", what); } } while (0)

int main()
{
	Keymap k;
	// the built-in map is r3i6nos's (DOS-APPS.md): A Enter, B Esc, X Backspace, Y Tab, L1 Alt, R1 increase, L2 Shift, R2 Ctrl, Select and Start the mouse buttons
	CHECK(k.map[A].kind == Action::Key && k.map[A].key == RETROK_RETURN, "default: A is Enter");
	CHECK(k.map[B].key == RETROK_ESCAPE && k.map[X].key == RETROK_BACKSPACE && k.map[Y].key == RETROK_TAB, "default: B Esc, X Backspace, Y Tab");
	CHECK(k.map[L1].key == RETROK_LALT && k.map[L2].key == RETROK_LSHIFT && k.map[R2].key == RETROK_LCTRL && k.map[R1].kind == Action::Increase, "default: L1 Alt, L2 Shift, R2 Ctrl, R1 increase");
	CHECK(k.map[Select].kind == Action::Click && k.map[Select].click == 0 && k.map[Start].click == 1, "default: Select left click, Start right click");
	CHECK(k.map[R3].kind == Action::Osk && k.map[Fn].key == RETROK_F1, "default: R3 the on-screen keyboard, Fn F1");
	{
		std::istringstream lines(k.text("X"));
		std::string l; int entries = 0;
		while (std::getline(lines, l)) entries += !l.empty() && l[0] != '#' && l.compare(0, 7, "program") != 0;
		CHECK(!k.any_user() && entries == 0, "nothing changed: no entries to save");
	}
	// a program folder's file changes the base, not the person's
	std::istringstream folder("# the program's author\nx = space\nL2 = none\nbogus = a\n");
	const auto bad = k.read(folder, false);
	CHECK(k.map[X].key == RETROK_SPACE && k.base[X].key == RETROK_SPACE && !k.user[X], "folder file: X is Space, as the base");
	CHECK(k.map[L2].kind == Action::None, "folder file: none unbinds");
	CHECK(bad.size() == 1 && bad[0] == "bogus=a", "folder file: an unknown line is reported");
	// the person's file marks what differs
	std::istringstream mine("a = lctrl\nSelect = mouse-middle\nx = space   # same as the base\nstart = backslash\n");
	k.read(mine, true);
	CHECK(k.map[A].key == RETROK_LCTRL && k.user[A], "user file: A is Ctrl");
	CHECK(k.map[Select].kind == Action::Click && k.map[Select].click == 2 && k.user[Select], "user file: Select is the middle button");
	CHECK(!k.user[X], "user file: a line equal to the base is not a change");
	CHECK(k.map[Start].key == RETROK_BACKSLASH, "user file: backslash is a key");
	// saving writes only the changes, and reading it back gives the same map
	const std::string saved = k.text("DOOM");
	CHECK(saved.find("a = lctrl") != std::string::npos && saved.find("select = mouse-middle") != std::string::npos && saved.find("\nx = ") == std::string::npos, "save: only what was changed");
	CHECK(saved.find("\nprogram = DOOM\n") != std::string::npos, "save: names the program, as a line a program is found by");
	Keymap again;
	std::istringstream folder2("x = space\nl2 = none\n");
	again.read(folder2, false);
	std::istringstream back(saved);
	again.read(back, true);
	bool equal = true;
	for (int i = 0; i < Buttons; i++) equal = equal && same(again.map[i], k.map[i]) && again.user[i] == k.user[i];
	CHECK(equal, "save then read gives the same map");
	// reset
	k.reset(A);
	CHECK(k.map[A].key == RETROK_RETURN && !k.user[A] && k.user[Select], "reset one: A is back, Select stays");
	k.reset_all();
	CHECK(!k.any_user() && k.map[Select].click == 0 && k.map[X].key == RETROK_SPACE, "reset all: back to the base (the folder's file still counts)");
	// set equal to the base is not a change
	k.set(B, key(RETROK_ESCAPE));
	CHECK(!k.user[B], "setting a button to what it already was is not a change");
	// names and labels
	Action a;
	CHECK(parse_action("lbracket", a) && a.key == RETROK_LEFTBRACKET && action_text(a) == "lbracket", "names: lbracket round trips");
	CHECK(parse_action("osk", a) && a.kind == Action::Osk, "names: osk");
	CHECK(!parse_action("hyper", a), "names: an unknown word is refused");
	CHECK(action_label(key(RETROK_PAGEDOWN)) == "Page down" && action_label(key(RETROK_F5)) == "F5" && action_label(key(RETROK_q)) == "Q" && action_label(click(1)) == "Mouse right" && action_label(Action{}) == "Nothing", "labels");
	bool all_named = true;
	for (const auto& e : key_table()) all_named = all_named && key_named(e.first) == e.second && key_name(e.second) == e.first;
	CHECK(all_named, "every key name round trips");
	int n = 0; for (int i = 0; i < 10; i++) n += remappable(Remappable[i]);
	CHECK(n == 10 && !remappable(L1) && !remappable(R1) && !remappable(L2) && !remappable(R2) && !remappable(R3) && !remappable(Fn) && !remappable(L3), "remappable: the ten, and not the modifiers, L3, R3 or Fn");
	// ---- which program: the host path, never the 8-character name
	CHECK(normalize_identity("/roms2/DOS/DOSBOOT/KEEN1/KEEN1.EXE") == "/DOS/DOSBOOT/KEEN1/KEEN1.EXE" && normalize_identity("/roms/DOS/DOSBOOT/KEEN1/KEEN1.EXE") == "/DOS/DOSBOOT/KEEN1/KEEN1.EXE", "identity: the same program on either card is one program");
	CHECK(normalize_identity("/mnt/card/DOS/X.EXE", {"/mnt/card"}) == "/DOS/X.EXE", "identity: another mount point can be named");
	CHECK(normalize_identity("Z:\\MOUNT.COM") == "Z:/MOUNT.COM", "identity: a DOS-only drive keeps its DOS path");
	CHECK(file_name("/DOS/A/START.EXE") != file_name("/DOS/B/START.EXE") && file_name("/DOS/A/START.EXE").rfind("START-", 0) == 0, "name: two START.EXE in different folders get different files");
	CHECK(file_name("/DOS/A/START.EXE") == file_name("/dos/a/start.exe"), "name: the case of a path does not change its file");
	CHECK(file_name("/DOS/My Game/A LONG NAME.EXE").rfind("ALONGNAM-", 0) == std::string::npos && file_name("/DOS/My Game/A LONG NAME.EXE").rfind("A_LONG_N-", 0) == 0, "name: a long name is cut to 8 and made safe");
	CHECK(file_name("/x/a.exe", 2).find("-2.TXT") != std::string::npos, "name: a second file for a name taken");
	char tmpl[256]; std::snprintf(tmpl, sizeof tmpl, "%s/keymaps.XXXXXX", std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp");
	const std::string dir = mkdtemp(tmpl) ? tmpl : "";
	CHECK(!dir.empty(), "a temporary folder");
	auto write = [&](const std::string& name, const std::string& text) { std::ofstream(dir + "/" + name) << text; };
	const std::string PA = "/DOS/GAMES/DOOM/START.EXE", Bp = "/DOS/GAMES/KEEN/START.EXE", Cp = "/DOS/My Game #2/START.EXE";
	CHECK(find_file(dir, PA).empty(), "find: nothing there yet");
	const std::string pa = new_file(dir, PA);
	CHECK(pa == dir + "/" + file_name(PA), "new file: the readable name");
	{ Keymap m; m.set(r3map::A, key(RETROK_LCTRL)); std::ofstream(pa) << m.text(PA); }
	CHECK(find_file(dir, PA) == pa, "find: the file that names the program");
	CHECK(find_file(dir, Bp).empty(), "find: another START.EXE does not get it");
	CHECK(find_file(dir, "/dos/games/doom/start.exe") == pa, "find: the case of the path does not matter");
	// a collision of file names: a file called what B's would be, but for another program, is never taken or written over
	write(file_name(Bp), "# someone else's\nprogram = /DOS/OTHER/THING.EXE\na = space\n");
	const std::string pb = new_file(dir, Bp);
	CHECK(pb == dir + "/" + file_name(Bp, 2), "new file: a name taken by another program's file is skipped");
	CHECK(file_program(dir + "/" + file_name(Bp)) == "/DOS/OTHER/THING.EXE", "the other program's file was left alone");
	// a file with no program line belongs to nobody
	write(file_name(Cp), "a = space\nb = space\n");
	CHECK(find_file(dir, Cp).empty() && new_file(dir, Cp) == dir + "/" + file_name(Cp, 2), "a file that names no program is never matched, nor written over");
	// found by contents, whatever it is called
	write("my notes.txt", "program = " + Cp + "\nx = lalt\n");
	CHECK(find_file(dir, Cp) == dir + "/my notes.txt", "find: by the program line, not the file name");
	CHECK(file_program(dir + "/my notes.txt") == Cp, "a path with spaces and a # reads back whole");
	{ Keymap m; std::ifstream in(dir + "/my notes.txt"); m.read(in, true); CHECK(m.program == Cp && m.map[X].key == RETROK_LALT && m.user[X], "reading a file keeps its program and its keys"); }
	{ Keymap m; std::istringstream in("program = /DOS/X.EXE\n"); m.read(in, false); CHECK(m.program.empty(), "a program folder's file does not set the program"); }
	write("notes.doc", "program = " + Bp + "\n");
	CHECK(find_file(dir, Bp).empty(), "only .TXT files count");
	{ Keymap m; m.set(B, key(RETROK_F2)); std::istringstream in(m.text(Cp)); Keymap n; n.read(in, true); CHECK(n.program == Cp && n.map[B].key == RETROK_F2, "text then read: the program and the change come back"); }
	std::string rm = "rm -rf '" + dir + "'"; if (std::system(rm.c_str()) != 0) {}
	std::printf("%s\n", fails ? "FAILED" : "all passed");
	return fails ? 1 : 0;
}
