// The system's notices (headphones, USB, the data card, power) shown over the picture: the logic, with no SDL, so a test can run it.
// SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
//
// The system keeps its notices in a file, one a line: "<a number that rises>\t<info|error>\t<text>" (the last few only). What was in the
// file when the host started is history and is not shown. An info notice shows for InfoMs; an error stays until a key or a button is
// pressed, and that press is used up (the program never sees it). One shows at a time, the rest wait their turn.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <deque>
#include <sstream>
#include <string>
#include <vector>

namespace mmtoast {

constexpr uint32_t InfoMs  = 3000;
constexpr size_t MaxWaiting = 8;

struct Line {
	long number    = 0;
	bool error     = false;
	std::string text = {};
};

// the well-formed lines of the file's text: a number, a tab, "info" or "error", a tab, the words
inline std::vector<Line> parse(const std::string& content)
{
	std::vector<Line> lines;
	std::istringstream in(content);
	std::string row;
	while (std::getline(in, row)) {
		const auto a = row.find('\t');
		const auto b = a == std::string::npos ? a : row.find('\t', a + 1);
		if (b == std::string::npos || a == 0) {
			continue;
		}
		char* end         = nullptr;
		const long number = std::strtol(row.c_str(), &end, 10);
		if (end != row.c_str() + a) {
			continue;
		}
		const std::string level = row.substr(a + 1, b - a - 1);
		if (level != "info" && level != "error") {
			continue;
		}
		std::string text = row.substr(b + 1);
		while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) {
			text.pop_back();
		}
		if (text.empty()) {
			continue;
		}
		lines.push_back({number, level == "error", text});
	}
	return lines;
}

class Toasts {
public:
	// the file's text when the host starts: all of it is history
	void prime(const std::string& content)
	{
		for (const auto& line : parse(content)) {
			if (line.number > seen_) {
				seen_ = line.number;
			}
		}
	}
	// the file's text again: what is newer than anything seen waits for its turn; true when what shows changed
	bool feed(const std::string& content, const uint32_t now_ms)
	{
		for (const auto& line : parse(content)) {
			if (line.number > seen_) {
				seen_ = line.number;
				if (waiting_.size() < MaxWaiting) {
					waiting_.push_back(line);
				}
			}
		}
		return advance(now_ms);
	}
	// time passes: an info notice ends, the next one starts; true when what shows changed
	bool tick(const uint32_t now_ms) { return advance(now_ms); }
	// a key or button went down: an error shown is dismissed and the press is used up (true); with none showing, false
	bool dismiss(const uint32_t now_ms)
	{
		if (!showing_ || !current_.error) {
			return false;
		}
		showing_ = false;
		advance(now_ms);
		return true;
	}
	bool showing() const { return showing_; }
	const Line& current() const { return current_; }

private:
	bool advance(const uint32_t now_ms)
	{
		bool changed = false;
		if (showing_ && !current_.error && static_cast<int32_t>(now_ms - since_) >= static_cast<int32_t>(InfoMs)) {
			showing_ = false;
			changed  = true;
		}
		if (!showing_ && !waiting_.empty()) {
			current_ = waiting_.front();
			waiting_.pop_front();
			since_   = now_ms;
			showing_ = true;
			changed  = true;
		}
		return changed;
	}

	long seen_ = 0;
	bool showing_ = false;
	uint32_t since_ = 0;
	Line current_ = {};
	std::deque<Line> waiting_ = {};
};

} // namespace mmtoast
