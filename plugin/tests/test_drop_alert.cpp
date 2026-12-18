// SPDX-License-Identifier: GPL-3.0-or-later
#include "airplay/drop_alert.hpp"

#include <doctest/doctest.h>

using namespace airplay;

namespace {

DisplayRow row(const std::string &id, const std::string &name, const std::string &state, const std::string &tip = "",
	       bool enabled = true)
{
	DisplayRow r;
	r.device_id = id;
	r.display_name = name;
	r.enabled = enabled;
	r.state = state;
	r.status_tooltip = tip.empty() ? state : tip;
	r.light = state == "live" ? Light::Green : Light::Red;
	return r;
}

} // namespace

TEST_CASE("DropTracker: all live shows the count and no banner")
{
	DropTracker t;
	CHECK(t.update({row("a", "Lobby", "live"), row("b", "Hall", "live")}, true).empty());
	CHECK(t.count_text() == "2 of 2 displays live");
	CHECK(t.banner_text().empty());
}

TEST_CASE("DropTracker: a live display that retries is a drop, named with its reason")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live"), row("b", "Hall", "live")}, true);
	const auto fresh = t.update({row("a", "Lobby", "retrying", "retrying\n: connection lost"), row("b", "Hall", "live")}, true);
	REQUIRE(fresh.size() == 1);
	CHECK(fresh[0].display_name == "Lobby");
	CHECK(t.count_text() == "1 of 2 displays live");
	CHECK(t.banner_text() == "Lobby stopped getting the stream: retrying : connection lost");
}

TEST_CASE("DropTracker: a drop is reported once, and clears when the display is live again")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live")}, true);
	CHECK(t.update({row("a", "Lobby", "retrying")}, true).size() == 1);
	CHECK(t.update({row("a", "Lobby", "connecting")}, true).empty());
	CHECK_FALSE(t.banner_text().empty());
	CHECK(t.update({row("a", "Lobby", "live")}, true).empty());
	CHECK(t.banner_text().empty());
	CHECK(t.update({row("a", "Lobby", "failed")}, true).size() == 1); // a second drop alerts again
}

TEST_CASE("DropTracker: a display that never came up is not a drop")
{
	DropTracker t;
	CHECK(t.update({row("a", "Lobby", "connecting")}, true).empty());
	CHECK(t.update({row("a", "Lobby", "failed")}, true).empty());
	CHECK(t.banner_text().empty());
	CHECK(t.count_text() == "0 of 1 display live");
}

TEST_CASE("DropTracker: a stopped output, disabled displays and scene skips raise nothing")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live"), row("b", "Hall", "live")}, true);
	CHECK(t.update({row("a", "Lobby", "idle"), row("b", "Hall", "idle")}, false).empty());
	CHECK(t.count_text().empty());
	CHECK(t.banner_text().empty());

	t.update({row("a", "Lobby", "live"), row("b", "Hall", "live")}, true);
	CHECK(t.update({row("a", "Lobby", "idle", "", false), row("b", "Hall", "live")}, true).empty()); // a unticked
	CHECK(t.count_text() == "1 of 1 display live");

	t.update({row("a", "Lobby", "live", "", true)}, true);
	CHECK(t.update({row("a", "Lobby", "off on this scene")}, true).empty());
	CHECK(t.count_text().empty());
	// Back from the skip scene: connecting is not a drop.
	CHECK(t.update({row("a", "Lobby", "connecting")}, true).empty());
	CHECK(t.banner_text().empty());
}

TEST_CASE("DropTracker: a planned CeilingGuard reconnect reads as a notice, not a drop")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live")}, true);
	t.note_planned_reconnect("a", "Lobby", "raising TV delay to 440 ms");
	CHECK(t.update({row("a", "Lobby", "connecting")}, true).empty());
	CHECK(t.dropped().empty());
	CHECK(t.banner_text() == "Lobby is reconnecting: raising TV delay to 440 ms");
	CHECK(t.update({row("a", "Lobby", "live")}, true).empty());
	CHECK(t.banner_text().empty());
	// After the notice cleared, a later drop is a real drop.
	CHECK(t.update({row("a", "Lobby", "retrying")}, true).size() == 1);
}

TEST_CASE("DropTracker: a live display with a ceiling warning (yellow light) still counts as live")
{
	DropTracker t;
	DisplayRow r = row("a", "Lobby", "live");
	r.light = Light::Yellow;
	t.update({r}, true);
	CHECK(t.count_text() == "1 of 1 display live");
	CHECK(t.dropped().empty());
}

TEST_CASE("DropTracker: a missing status still gives a reason")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live")}, true);
	DisplayRow r = row("a", "Lobby", "");
	r.status_tooltip.clear();
	t.update({r}, true);
	CHECK(t.banner_text() == "Lobby stopped getting the stream: no status from the helper");
}

TEST_CASE("DropTracker: a notice survives a live row that arrives before the restart")
{
	DropTracker t;
	t.update({row("a", "Lobby", "live")}, true);
	t.note_planned_reconnect("a", "Lobby", "raising TV delay to 440 ms");
	CHECK(t.update({row("a", "Lobby", "live")}, true).empty());
	CHECK(t.update({row("a", "Lobby", "connecting")}, true).empty());
	CHECK(t.dropped().empty());
	CHECK(t.banner_text() == "Lobby is reconnecting: raising TV delay to 440 ms");
	CHECK(t.update({row("a", "Lobby", "live")}, true).empty());
	CHECK(t.banner_text().empty());
}

TEST_CASE("DropTracker: a reconnect that never finishes becomes a drop")
{
	DropTracker t;
	const auto t0 = DropClock::now();
	t.update({row("a", "Lobby", "live")}, true, t0);
	t.note_planned_reconnect("a", "Lobby", "raising TV delay", t0);
	CHECK(t.update({row("a", "Lobby", "connecting")}, true, t0 + std::chrono::seconds(10)).empty());
	CHECK(t.banner_text() == "Lobby is reconnecting: raising TV delay");
	const auto late = t.update({row("a", "Lobby", "connecting")}, true, t0 + kPlannedReconnectLimit + std::chrono::seconds(1));
	CHECK(late.size() == 1);
	CHECK(t.dropped().size() == 1);
}
