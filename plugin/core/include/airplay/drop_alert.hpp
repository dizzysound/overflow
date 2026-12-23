// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// Tells the operator when a display that was receiving the stream stops, so
// it shows even when other docks are in front. Pure logic: the dock paints
// the banner, the controller feeds it the rows.
#pragma once

#include "airplay/viewmodel.hpp"

#include <chrono>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace airplay {

using DropClock = std::chrono::steady_clock;
// A planned reconnect that is not live again after this long counts as a drop.
constexpr std::chrono::seconds kPlannedReconnectLimit{60};

struct DroppedDisplay {
	std::string device_id;
	std::string display_name;
	std::string reason; // why it is not live, in plain words
	std::string detail; // the full status, for the log
};

class DropTracker {
public:
	// Rows as the dock shows them (after scene skips). `running` is the
	// output state: a stopped output has no live displays and no drops.
	// Returns the displays that dropped on this call (for a notification).
	std::vector<DroppedDisplay> update(const std::vector<DisplayRow> &rows, bool running,
					   DropClock::time_point now = DropClock::now());

	// CeilingGuard (or another planned restart) is reconnecting this display.
	// It reads as a short notice, not a drop, until it is live again.
	void note_planned_reconnect(const std::string &device_id, const std::string &display_name,
				    const std::string &detail,
				    DropClock::time_point now = DropClock::now());

	// Displays that dropped and are not live again yet.
	const std::vector<DroppedDisplay> &dropped() const { return dropped_; }
	// Displays in a planned reconnect.
	const std::vector<DroppedDisplay> &reconnecting() const { return reconnecting_; }
	int live() const { return live_; }
	int total() const { return total_; }

	// The banner holds only planned-reconnect notices: nothing has dropped.
	bool banner_is_notice() const { return dropped_.empty() && !reconnecting_.empty(); }

	// "2 of 3 displays live". Empty when no display is selected or the output is stopped.
	std::string count_text() const;
	// One line per dropped display ("Lobby TV stopped: ..."), then the notices.
	// Empty when all is well.
	std::string banner_text() const;

private:
	std::set<std::string> was_live_;
	std::vector<DroppedDisplay> dropped_;
	std::vector<DroppedDisplay> reconnecting_;
	struct Planned {
		DroppedDisplay display;
		DropClock::time_point since;
		bool left_live = false; // seen not live since the note
	};
	std::map<std::string, Planned> planned_; // waiting for the display to come back
	int live_ = 0;
	int total_ = 0;
	bool running_ = false;
};

} // namespace airplay
