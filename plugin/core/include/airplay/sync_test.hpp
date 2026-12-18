// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The per-display sync test: a test picture with a regular flash and a click at
// the same instants, sent to one display only. The helper does the sending; this
// is the status the dock shows and the wording around it.
#pragma once

#include "airplay/settings.hpp"

#include <string>

namespace airplay {

// How long one test runs, in seconds.
constexpr int kSyncTestSeconds = 30;

struct SyncTestStatus {
	bool running = false;
	bool pending = false; // a start was sent and the helper has not answered yet
	int seconds = 0;     // length of the running test
	std::string ended;   // why the last test ended ("done", "stopped", ...); empty if none yet
	std::string refused; // why the last start was refused; empty if it was not
};

// One line for the dialog about how a test ended or was refused, empty if neither.
std::string sync_test_result_text(const SyncTestStatus &status);

// The TV delay Overflow is using for a display, and how to change it.
// effective_ms is the delay the helper last reported for the live session
// (0 if it has not reported one yet). With in_session false the TV is not connected:
// the text names the saved setting, not a delay in use.
std::string sync_test_delay_text(const DisplaySettings &display, int global_fixed_ms, int effective_ms,
                                 bool in_session = true);

// What to look and listen for while the test runs.
std::string sync_test_instructions();

} // namespace airplay
