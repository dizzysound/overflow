// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/sync_test.hpp"

namespace airplay {

std::string sync_test_result_text(const SyncTestStatus &s)
{
	if (s.running)
		return {};
	if (s.refused == "not_live")
		return "This TV is not live. Start the stream and wait for the green light, then try again.";
	if (s.refused == "no_audio")
		return "This TV has no audio feed, so the click cannot play. Check that OBS audio is flowing, then try again.";
	if (s.refused == "helper_too_old")
		return "The helper program is too old for this test. Update the plugin and its helper together.";
	if (!s.refused.empty())
		return "The test did not start.";
	if (s.ended == "done")
		return "The test finished.";
	if (s.ended == "stopped")
		return "The test was stopped.";
	if (s.ended == "replaced")
		return "The test stopped because another TV is being tested.";
	if (s.ended == "display_offline")
		return "The test stopped because this TV disconnected.";
	return {};
}

std::string sync_test_delay_text(const DisplaySettings &d, int global_fixed_ms, int effective_ms,
                                 bool in_session)
{
	const bool fixed = d.latency_ms > 0;
	const bool global = !fixed && global_fixed_ms > 0;
	const int ms = effective_ms > 0 ? effective_ms : fixed ? d.latency_ms : global ? global_fixed_ms : 0;

	std::string out;
	if (!in_session) {
		out = ms > 0 && (fixed || global)
			      ? "TV delay setting: " + std::to_string(ms) + " ms (saved). It applies when this TV is live."
			      : "TV delay setting: Auto. This TV is not live, so no delay is in use.";
	} else if (ms > 0) {
		out = "TV delay in use: " + std::to_string(ms) + " ms. ";
		if (fixed)
			out += "You set this value.";
		else if (global)
			out += "It comes from the global TV delay setting.";
		else
			out += "Overflow measured it and sets it for you (Auto).";
	} else {
		out = "TV delay in use: not measured yet. It appears after the TV has been live for a few seconds.";
	}
	out += "\nTo change it: right-click this display in the dock, choose Display settings, and set TV delay. "
	       "Auto picks a value for you; a number you type stays fixed.";
	return out;
}

std::string sync_test_instructions()
{
	return "While the test runs, this TV shows color bars that flash white once a second, "
	       "and plays a short click at each flash. The flash and the click should come together. "
	       "Picture and sound are sent with the same TV delay, so if they do not match, the TV adds "
	       "its own delay to one of them. Try the TV's game or PC picture mode, or its audio delay "
	       "setting. Only this TV is affected; the other displays keep the live stream.";
}

} // namespace airplay
