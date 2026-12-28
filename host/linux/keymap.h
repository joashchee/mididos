// The pad's keymaps: the buttons, what each sends, the files that change it (SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception).
// No SDL, so tests/test_pad.sh compiles it on its own.
//
// A keymap belongs to ONE program, named by where its file is: the host path of the executable (card root taken off), kept in the
// file as `program = <path>`. DOS's 8-character names collide (two games with a START.EXE); the host path does not. The file's own
// name is only for people (`KEEN1-3F9A2C1B.TXT`); a program's file is found by reading the `program` lines, never by the name, and
// a file is never overwritten for a program it does not name.
//
// Three layers, the last one winning: the built-in map, a program folder's r3i6nos-pad.txt (what the program's author asks for),
// and the person's own file, made by the menu's Keymap page. Lines are `button = key`.
#pragma once

#include <dirent.h>
#include <sys/stat.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <istream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "keyboard.h"

namespace r3map {

enum Button { B, A, X, Y, L1, R1, L2, R2, Up, Down, Left, Right, Select, Start, L3, R3, Fn, Buttons };
inline const char* const ButtonNames[Buttons] = {"b", "a", "x", "y", "l1", "r1", "l2", "r2", "up", "down", "left", "right", "select", "start", "l3", "r3", "fn"};

// The buttons a person may remap, in the order the Keymap page lists them. The others are the system's (the mapping's modifiers, chords and toggles).
inline constexpr int Remappable[10] = {Up, Down, Left, Right, A, B, X, Y, Select, Start};
inline bool remappable(const int b)
{
	for (const int r : Remappable) {
		if (r == b) {
			return true;
		}
	}
	return false;
}

struct Action {
	enum Kind { None, Key, Click, Increase, Osk } kind = None;
	KBD_KEYS key                                       = KBD_NONE;
	int click                                          = 0; // 0 left, 1 right, 2 middle
};

inline std::string trimmed(const std::string& s)
{
	const auto a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) {
		return "";
	}
	return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// `program = /DOS/DOSBOOT/KEEN1/KEEN1.EXE`: the path kept as written (spaces and case), no comment cut, since a path may hold a #.
inline bool is_program_line(const std::string& line)
{
	const auto t = trimmed(line);
	if (t.size() < 7 || t.compare(0, 7, "program") != 0) {
		return false;
	}
	const auto rest = trimmed(t.substr(7));
	return !rest.empty() && rest[0] == '=';
}
inline std::string program_line(const std::string& line)
{
	if (!is_program_line(line)) {
		return "";
	}
	const auto t = trimmed(line);
	return trimmed(t.substr(t.find('=') + 1));
}

inline Action key(const KBD_KEYS k)
{
	Action a;
	a.kind = Action::Key;
	a.key  = k;
	return a;
}
inline Action click(const int c)
{
	Action a;
	a.kind  = Action::Click;
	a.click = c;
	return a;
}
inline Action of_kind(const Action::Kind kind)
{
	Action a;
	a.kind = kind;
	return a;
}
inline bool same(const Action& a, const Action& b)
{
	return a.kind == b.kind && (a.kind != Action::Key || a.key == b.key) && (a.kind != Action::Click || a.click == b.click);
}

inline const std::vector<std::pair<std::string, KBD_KEYS>>& key_table()
{
	static const std::vector<std::pair<std::string, KBD_KEYS>> table = {
	        {"esc", KBD_esc},           {"enter", KBD_enter},   {"space", KBD_space},       {"tab", KBD_tab},         {"backspace", KBD_backspace},
	        {"up", KBD_up},             {"down", KBD_down},     {"left", KBD_left},         {"right", KBD_right},     {"home", KBD_home},
	        {"end", KBD_end},           {"pgup", KBD_pageup},   {"pgdn", KBD_pagedown},     {"insert", KBD_insert},   {"delete", KBD_delete},
	        {"lshift", KBD_leftshift},  {"lctrl", KBD_leftctrl}, {"lalt", KBD_leftalt},     {"minus", KBD_minus},     {"equals", KBD_equals},
	        {"comma", KBD_comma},       {"period", KBD_period}, {"slash", KBD_slash},       {"backslash", KBD_backslash}, {"semicolon", KBD_semicolon},
	        {"quote", KBD_quote},       {"lbracket", KBD_leftbracket}, {"rbracket", KBD_rightbracket}, {"grave", KBD_grave},
	        {"f1", KBD_f1},             {"f2", KBD_f2},         {"f3", KBD_f3},             {"f4", KBD_f4},           {"f5", KBD_f5},
	        {"f6", KBD_f6},             {"f7", KBD_f7},         {"f8", KBD_f8},             {"f9", KBD_f9},           {"f10", KBD_f10},
	        {"f11", KBD_f11},           {"f12", KBD_f12},       {"0", KBD_0},               {"1", KBD_1},             {"2", KBD_2},
	        {"3", KBD_3},               {"4", KBD_4},           {"5", KBD_5},               {"6", KBD_6},             {"7", KBD_7},
	        {"8", KBD_8},               {"9", KBD_9},           {"a", KBD_a},               {"b", KBD_b},             {"c", KBD_c},
	        {"d", KBD_d},               {"e", KBD_e},           {"f", KBD_f},               {"g", KBD_g},             {"h", KBD_h},
	        {"i", KBD_i},               {"j", KBD_j},           {"k", KBD_k},               {"l", KBD_l},             {"m", KBD_m},
	        {"n", KBD_n},               {"o", KBD_o},           {"p", KBD_p},               {"q", KBD_q},             {"r", KBD_r},
	        {"s", KBD_s},               {"t", KBD_t},           {"u", KBD_u},               {"v", KBD_v},             {"w", KBD_w},
	        {"x", KBD_x},               {"y", KBD_y},           {"z", KBD_z}};
	return table;
}

inline KBD_KEYS key_named(const std::string& name)
{
	for (const auto& e : key_table()) {
		if (e.first == name) {
			return e.second;
		}
	}
	return KBD_NONE;
}

inline std::string key_name(const KBD_KEYS k)
{
	for (const auto& e : key_table()) {
		if (e.second == k) {
			return e.first;
		}
	}
	return "";
}

inline std::string lowered(const std::string& text)
{
	std::string out;
	for (const char c : text) {
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
			out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
	}
	return out;
}

// A value in a keymap file (already lowered): a key, mouse-left, mouse-right, mouse-middle, increase, osk or none.
inline bool parse_action(const std::string& what, Action& out)
{
	if (what == "none") {
		out = {};
	} else if (what == "mouse-left") {
		out = click(0);
	} else if (what == "mouse-right") {
		out = click(1);
	} else if (what == "mouse-middle") {
		out = click(2);
	} else if (what == "increase") {
		out = of_kind(Action::Increase);
	} else if (what == "osk") {
		out = of_kind(Action::Osk);
	} else if (key_named(what) != KBD_NONE) {
		out = key(key_named(what));
	} else {
		return false;
	}
	return true;
}

inline std::string action_text(const Action& a) // the file's word for it
{
	switch (a.kind) {
	case Action::Key: return key_name(a.key);
	case Action::Click: return a.click == 1 ? "mouse-right" : a.click == 2 ? "mouse-middle" : "mouse-left";
	case Action::Increase: return "increase";
	case Action::Osk: return "osk";
	default: return "none";
	}
}

inline std::string action_label(const Action& a) // what the Keymap page shows
{
	switch (a.kind) {
	case Action::Key: {
		static const std::pair<const char*, const char*> shown[] = {
		        {"esc", "Esc"},       {"enter", "Enter"},    {"space", "Space"},    {"tab", "Tab"},           {"backspace", "Backspace"},
		        {"up", "Up"},         {"down", "Down"},      {"left", "Left"},      {"right", "Right"},       {"home", "Home"},
		        {"end", "End"},       {"pgup", "Page up"},   {"pgdn", "Page down"}, {"insert", "Insert"},     {"delete", "Delete"},
		        {"lshift", "Shift"},  {"lctrl", "Ctrl"},     {"lalt", "Alt"},       {"minus", "-"},           {"equals", "="},
		        {"comma", ","},       {"period", "."},       {"slash", "/"},        {"backslash", "\\"},      {"semicolon", ";"},
		        {"quote", "'"},       {"lbracket", "["},     {"rbracket", "]"},     {"grave", "`"}};
		const std::string name = key_name(a.key);
		for (const auto& s : shown) {
			if (name == s.first) {
				return s.second;
			}
		}
		std::string up;
		for (const char c : name) {
			up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		}
		return up; // letters, digits and F1 to F12
	}
	case Action::Click: return a.click == 1 ? "Mouse right" : a.click == 2 ? "Mouse middle" : "Mouse left";
	case Action::Increase: return "Increase (R1)";
	case Action::Osk: return "On-screen keyboard";
	default: return "Nothing";
	}
}

class Keymap {
public:
	Action map[Buttons];  // what each button does now
	Action base[Buttons]; // before the person's own file: the built-in map and the program folder's
	bool user[Buttons] = {}; // the person changed this one
	std::string program = {}; // the `program = ` line of a file read as the person's: the host path it is for (empty: none)

	Keymap() { defaults(); }

	// The built-in map; R3 opens the on-screen keyboard.
	void defaults()
	{
		const Action d[Buttons] = {key(KBD_esc),    key(KBD_enter),  key(KBD_backspace), key(KBD_tab),       key(KBD_leftalt),    of_kind(Action::Increase),
		                           key(KBD_leftshift), key(KBD_leftctrl), key(KBD_up),     key(KBD_down),      key(KBD_left),       key(KBD_right),
		                           click(0),        click(1),        click(0),           of_kind(Action::Osk), key(KBD_f1)};
		for (int i = 0; i < Buttons; ++i) {
			map[i]  = d[i];
			base[i] = d[i];
			user[i] = false;
		}
	}

	// Read `button = key` lines. A person's file (as_user) marks what differs from the base; a program folder's changes the base itself.
	// Returns the lines it could not read, one text each.
	std::vector<std::string> read(std::istream& in, const bool as_user)
	{
		std::vector<std::string> unknown;
		std::string line;
		while (std::getline(in, line)) {
			if (const auto value = program_line(line); !value.empty() || is_program_line(line)) {
				if (as_user) {
					program = value;
				}
				continue;
			}
			const auto text  = lowered(line.substr(0, line.find('#')));
			const auto equal = text.find('=');
			if (equal == std::string::npos) {
				continue;
			}
			const auto name = text.substr(0, equal);
			const auto what = text.substr(equal + 1);
			int button      = -1;
			for (int i = 0; i < Buttons; ++i) {
				if (name == ButtonNames[i]) {
					button = i;
				}
			}
			Action a;
			if (button < 0 || !parse_action(what, a)) {
				unknown.push_back(text);
				continue;
			}
			if (as_user) {
				set(button, a);
			} else {
				map[button]  = a;
				base[button] = a;
			}
		}
		return unknown;
	}

	void set(const int b, const Action& a)
	{
		map[b]  = a;
		user[b] = !same(a, base[b]);
	}
	void reset(const int b)
	{
		map[b]  = base[b];
		user[b] = false;
	}
	void reset_all()
	{
		for (int i = 0; i < Buttons; ++i) {
			reset(i);
		}
	}
	bool any_user() const
	{
		for (int i = 0; i < Buttons; ++i) {
			if (user[i]) {
				return true;
			}
		}
		return false;
	}

	// The person's file: only what they changed, so a later release's better defaults still reach the rest.
	std::string text(const std::string& identity) const
	{
		std::ostringstream out;
		out << "# mididos keymap: the buttons you changed in the menu's Keymap page (L1 + R1, then Keymap), for the one program named here.\n"
		    << "program = " << identity << "\n"
		    << "# `button = key`; keys: a-z 0-9 f1-f12 esc enter space tab backspace up down left right home end pgup pgdn insert delete lshift lctrl lalt\n"
		    << "# minus equals comma period slash backslash semicolon quote lbracket rbracket grave; also mouse-left mouse-right mouse-middle none.\n";
		for (int i = 0; i < Buttons; ++i) {
			if (user[i]) {
				out << ButtonNames[i] << " = " << action_text(map[i]) << "\n";
			}
		}
		return out.str();
	}
};

// ---- which program, and which file

// The host path of the executable as one stable text: slashes forward, a card's mount point (/roms2/, /roms/ or any of `roots`) taken off, so the same program
// on either card, or the card in another unit, has the same identity. Programs DOSBox does not read from the host ("Z:\\MOUNT.COM") keep their DOS path.
inline std::string normalize_identity(std::string path, const std::vector<std::string>& roots = {})
{
	for (auto& c : path) {
		if (c == '\\') {
			c = '/';
		}
	}
	std::vector<std::string> all = roots;
	all.push_back("/roms2/");
	all.push_back("/roms/");
	for (auto root : all) {
		if (!root.empty() && root.back() != '/') {
			root += '/';
		}
		if (!root.empty() && path.size() > root.size() && path.compare(0, root.size(), root) == 0) {
			return "/" + path.substr(root.size());
		}
	}
	return path;
}

inline std::string fold(const std::string& s) // exFAT and DOS do not tell cases apart
{
	std::string out;
	for (const char c : s) {
		out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return out;
}

inline bool same_program(const std::string& a, const std::string& b)
{
	return !a.empty() && fold(a) == fold(b);
}

inline uint32_t fnv1a(const std::string& s)
{
	uint32_t h = 2166136261u;
	for (const char c : s) {
		h ^= static_cast<unsigned char>(c);
		h *= 16777619u;
	}
	return h;
}

inline std::string base_name(const std::string& identity) // the executable's name, for the screen
{
	const auto slash = identity.find_last_of("/\\");
	return slash == std::string::npos ? identity : identity.substr(slash + 1);
}

// A file name for people: up to 8 letters of the program's name, then 8 hex digits of its path's hash, `KEEN1-3F9A2C1B.TXT`; a number after it if that name is taken.
inline std::string file_name(const std::string& identity, const int n = 1)
{
	std::string stem;
	for (const char c : base_name(identity)) {
		if (c == '.') {
			break;
		}
		if (stem.size() < 8) {
			stem += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '_';
		}
	}
	if (stem.empty()) {
		stem = "PROGRAM";
	}
	char hex[16];
	std::snprintf(hex, sizeof hex, "%08X", static_cast<unsigned>(fnv1a(fold(identity))));
	return stem + "-" + hex + (n > 1 ? "-" + std::to_string(n) : "") + ".TXT";
}

inline bool ends_txt(const std::string& name)
{
	return name.size() > 4 && fold(name.substr(name.size() - 4)) == ".txt";
}

// The program a keymap file is for: its `program =` line, or "" (no such line: a file that names no program belongs to none).
inline std::string file_program(const std::string& path)
{
	std::ifstream in(path);
	std::string line;
	for (int i = 0; i < 40 && std::getline(in, line); ++i) {
		if (is_program_line(line)) {
			return program_line(line);
		}
	}
	return "";
}

// The file in `dir` that names this program, or "". Found by what the files say, not by what they are called.
inline std::string find_file(const std::string& dir, const std::string& identity)
{
	DIR* d = opendir(dir.c_str());
	if (!d) {
		return "";
	}
	std::string found;
	int seen = 0;
	while (const dirent* e = readdir(d)) {
		const std::string name = e->d_name;
		if (!ends_txt(name) || ++seen > 2000) {
			continue;
		}
		const std::string path = dir + "/" + name;
		struct stat st;
		if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > 65536) {
			continue;
		}
		if (same_program(file_program(path), identity)) {
			found = path;
			break;
		}
	}
	closedir(d);
	return found;
}

// A path for a new file for this program: its readable name, the first one nothing else uses (a file there for another program is never touched).
inline std::string new_file(const std::string& dir, const std::string& identity)
{
	for (int n = 1; n < 100; ++n) {
		const std::string path = dir + "/" + file_name(identity, n);
		struct stat st;
		if (stat(path.c_str(), &st) != 0) {
			return path;
		}
		if (same_program(file_program(path), identity)) {
			return path;
		}
	}
	return "";
}

} // namespace r3map
