// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/sync_test.hpp"

#include <doctest/doctest.h>

#include <string>

using namespace airplay;

static bool has(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

TEST_CASE("sync test delay text: Auto shows the delay the helper reported")
{
	DisplaySettings d;
	const std::string t = sync_test_delay_text(d, 0, 1200);
	CHECK(has(t, "1200 ms"));
	CHECK(has(t, "Auto"));
	CHECK(has(t, "Display settings"));
	CHECK(has(t, "TV delay"));
}

TEST_CASE("sync test delay text: a fixed delay is the one the display is set to")
{
	DisplaySettings d;
	d.latency_ms = 800;
	const std::string t = sync_test_delay_text(d, 0, 0);
	CHECK(has(t, "800 ms"));
	CHECK(has(t, "You set this value"));
	// The reported delay wins over the setting, because it is what the stream uses.
	CHECK(has(sync_test_delay_text(d, 0, 805), "805 ms"));
}

TEST_CASE("sync test delay text: offline shows the saved setting, not a delay in use")
{
	DisplaySettings d;
	d.latency_ms = 800;
	const std::string t = sync_test_delay_text(d, 0, 0, false);
	CHECK(has(t, "800 ms"));
	CHECK(has(t, "saved"));
	CHECK(!has(t, "in use"));
	CHECK(!has(sync_test_delay_text(DisplaySettings{}, 0, 0, false), "in use:"));
}

TEST_CASE("sync test delay text: the global delay is named when no display delay is set")
{
	DisplaySettings d;
	const std::string t = sync_test_delay_text(d, 1500, 0);
	CHECK(has(t, "1500 ms"));
	CHECK(has(t, "global"));
}

TEST_CASE("sync test delay text: says so when nothing is known yet")
{
	DisplaySettings d;
	const std::string t = sync_test_delay_text(d, 0, 0);
	CHECK(has(t, "not measured yet"));
	CHECK(has(t, "Display settings"));
}

TEST_CASE("sync test result text covers each way a test ends")
{
	SyncTestStatus s;
	CHECK(sync_test_result_text(s).empty());
	s.ended = "done";
	CHECK(has(sync_test_result_text(s), "finished"));
	s.ended = "stopped";
	CHECK(has(sync_test_result_text(s), "stopped"));
	s.ended = "display_offline";
	CHECK(has(sync_test_result_text(s), "disconnected"));
	s = SyncTestStatus{};
	s.refused = "not_live";
	CHECK(has(sync_test_result_text(s), "not live"));
	s.running = true;
	CHECK(sync_test_result_text(s).empty());
}
