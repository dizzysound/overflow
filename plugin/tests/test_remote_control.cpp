// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/remote_control.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

using airplay::DisplayRow;
using airplay::RemoteControl;

namespace {

struct FakeBackend : airplay::RemoteBackend {
	std::vector<DisplayRow> rows_;
	bool running_ = false;
	std::vector<std::string> calls;

	std::vector<DisplayRow> rows() const override { return rows_; }
	bool running() const override { return running_; }
	void user_start() override
	{
		running_ = true;
		calls.push_back("start");
	}
	void user_stop() override
	{
		running_ = false;
		calls.push_back("stop");
	}
	void set_display_enabled(const std::string &id, bool on) override
	{
		for (DisplayRow &r : rows_)
			if (r.device_id == id)
				r.enabled = on;
		calls.push_back(std::string(on ? "on " : "off ") + id);
	}
	void set_location_enabled(const std::string &loc, bool on) override
	{
		for (DisplayRow &r : rows_)
			if (r.location == loc)
				r.enabled = on;
		calls.push_back(std::string(on ? "loc-on " : "loc-off ") + loc);
	}
	FakeBackend()
	{
		DisplayRow a;
		a.device_id = "AA:01";
		a.display_name = "Lobby";
		a.location = "Foyer";
		a.enabled = true;
		a.state = "streaming";
		DisplayRow b;
		b.device_id = "AA:02";
		b.display_name = "Cry Room";
		b.location = "Foyer";
		DisplayRow c;
		c.device_id = "AA:03";
		c.display_name = "Cry Room";
		rows_ = {a, b, c};
	}
};

nlohmann::json body(const airplay::RemoteResult &r)
{
	return nlohmann::json::parse(r.json);
}

} // namespace

TEST_CASE("blank stops a running output and restore starts it again")
{
	FakeBackend b;
	b.running_ = true;
	RemoteControl rc(b);
	auto r = rc.blank();
	CHECK(r.ok);
	CHECK_FALSE(b.running_);
	CHECK(body(r)["blanked"] == true);
	CHECK(rc.blanked());
	rc.restore();
	CHECK(b.running_);
	CHECK_FALSE(rc.blanked());
	CHECK(b.calls == std::vector<std::string>{"stop", "start"});
}

TEST_CASE("blank while already stopped does nothing, and restore then does not start")
{
	FakeBackend b;
	RemoteControl rc(b);
	rc.blank();
	CHECK_FALSE(rc.blanked());
	rc.restore();
	CHECK(b.calls.empty());
}

TEST_CASE("a second blank keeps the first one's memory")
{
	FakeBackend b;
	b.running_ = true;
	RemoteControl rc(b);
	rc.blank();
	rc.blank();
	rc.restore();
	CHECK(b.running_);
}

TEST_CASE("toggle_blank alternates")
{
	FakeBackend b;
	b.running_ = true;
	RemoteControl rc(b);
	rc.toggle_blank();
	CHECK_FALSE(b.running_);
	rc.toggle_blank();
	CHECK(b.running_);
}

TEST_CASE("start and stop clear the blank memory")
{
	FakeBackend b;
	b.running_ = true;
	RemoteControl rc(b);
	rc.blank();
	rc.start_all();
	CHECK_FALSE(rc.blanked());
	rc.blank();
	rc.stop_all();
	CHECK_FALSE(rc.blanked());
	rc.restore(); // nothing to restore
	CHECK_FALSE(b.running_);
}

TEST_CASE("a display is found by id or by name, in any case")
{
	FakeBackend b;
	RemoteControl rc(b);
	CHECK(rc.set_display("aa:02", true).ok);
	CHECK(b.rows_[1].enabled);
	CHECK(rc.set_display("LOBBY", false).ok);
	CHECK_FALSE(b.rows_[0].enabled);
}

TEST_CASE("an ambiguous name, an unknown name and an empty name are errors that change nothing")
{
	FakeBackend b;
	RemoteControl rc(b);
	auto amb = rc.set_display("cry room", true);
	CHECK_FALSE(amb.ok);
	CHECK(amb.error.find("id") != std::string::npos);
	CHECK_FALSE(rc.set_display("Nowhere", true).ok);
	CHECK_FALSE(rc.set_display("", true).ok);
	CHECK(b.calls.empty());
	CHECK(body(amb)["success"] == false);
}

TEST_CASE("a location switches every display in it")
{
	FakeBackend b;
	RemoteControl rc(b);
	CHECK(rc.set_location("foyer", true).ok);
	CHECK(b.rows_[0].enabled);
	CHECK(b.rows_[1].enabled);
	CHECK_FALSE(b.rows_[2].enabled);
	CHECK_FALSE(rc.set_location("Attic", true).ok);
	CHECK_FALSE(rc.set_location("", true).ok);
}

TEST_CASE("status lists the displays and changes nothing")
{
	FakeBackend b;
	RemoteControl rc(b);
	auto j = body(rc.status());
	CHECK(j["success"] == true);
	CHECK(j["running"] == false);
	REQUIRE(j["displays"].size() == 3);
	CHECK(j["displays"][0]["id"] == "AA:01");
	CHECK(j["displays"][0]["name"] == "Lobby");
	CHECK(j["displays"][0]["enabled"] == true);
	CHECK(j["displays"][0]["state"] == "streaming");
	CHECK(b.calls.empty());
}

TEST_CASE("handle routes vendor request types and reads their data")
{
	FakeBackend b;
	RemoteControl rc(b);
	CHECK(rc.handle("start", "").ok);
	CHECK(b.running_);
	CHECK(rc.handle("blank", "{}").ok);
	CHECK_FALSE(b.running_);
	CHECK(rc.handle("restore", "{}").ok);
	CHECK(b.running_);
	CHECK(rc.handle("display_on", "{\"display\":\"AA:02\"}").ok);
	CHECK(b.rows_[1].enabled);
	CHECK(rc.handle("display_off", "{\"display\":\"AA:02\"}").ok);
	CHECK_FALSE(b.rows_[1].enabled);
	CHECK(rc.handle("location_on", "{\"location\":\"Foyer\"}").ok);
	CHECK(rc.handle("location_off", "{\"location\":\"Foyer\"}").ok);
	CHECK(rc.handle("status", "").ok);
	CHECK(rc.handle("stop", "").ok);
	CHECK_FALSE(b.running_);
}

TEST_CASE("handle rejects bad requests without touching anything")
{
	FakeBackend b;
	RemoteControl rc(b);
	CHECK_FALSE(rc.handle("explode", "").ok);
	CHECK_FALSE(rc.handle("blank", "not json").ok);
	CHECK_FALSE(rc.handle("blank", "[1]").ok);
	CHECK_FALSE(rc.handle("display_on", "{}").ok);
	CHECK_FALSE(rc.handle("display_on", "{\"display\":5}").ok);
	CHECK_FALSE(rc.handle("location_off", "{\"location\":null}").ok);
	CHECK(b.calls.empty());
	CHECK(body(rc.handle("explode", ""))["error"] == "unknown request \"explode\"");
}

TEST_CASE("a Start or Stop from outside forgets a pending restore")
{
	FakeBackend b;
	b.running_ = true;
	RemoteControl rc(b);
	rc.blank();
	CHECK(rc.blanked());
	b.running_ = false;
	rc.note_external_output_change(); // the operator clicked Stop in the dock
	CHECK_FALSE(rc.blanked());
	b.calls.clear();
	rc.restore();
	CHECK(b.calls.empty());
}

TEST_CASE("the handler's own start and stop do not count as outside changes")
{
	struct Reporting : FakeBackend {
		RemoteControl *rc = nullptr;
		void user_stop() override
		{
			FakeBackend::user_stop();
			rc->note_external_output_change(); // the controller reports every stop
		}
	} b;
	b.running_ = true;
	RemoteControl rc(b);
	b.rc = &rc;
	rc.blank();
	CHECK(rc.blanked());
}

TEST_CASE("locations match the exact spelling first and refuse an ambiguous match")
{
	FakeBackend b;
	b.rows_[0].location = "Lobby";
	b.rows_[1].location = "lobby";
	RemoteControl rc(b);
	auto r = rc.set_location("Lobby", false);
	CHECK(r.ok);
	CHECK(b.calls.back() == "loc-off Lobby");
	b.calls.clear();
	r = rc.set_location("LOBBY", false);
	CHECK_FALSE(r.ok);
	CHECK(b.calls.empty());
}

TEST_CASE("a rejected request still carries the state fields")
{
	FakeBackend b;
	RemoteControl rc(b);
	const auto j = body(rc.set_display("nope", true));
	CHECK(j["success"] == false);
	CHECK(j.contains("error"));
	CHECK(j.contains("running"));
	CHECK(j.contains("blanked"));
	CHECK(j["displays"].size() == 3);
}

TEST_CASE("a request is refused from the last status, without touching the backend")
{
	FakeBackend b;
	RemoteControl rc(b);
	const std::string status = rc.status().json;
	auto error = [&](const char *type, const char *data) {
		return airplay::request_error(type, data, status);
	};

	CHECK(error("display_on", R"({"display":"No Such TV"})") == "no display \"No Such TV\"");
	CHECK(error("display_off", "{}") == "missing display");
	CHECK(error("location_on", R"({"location":"Nowhere"})") == "no location \"Nowhere\"");
	CHECK_FALSE(error("display_on", R"({"display":"Cry Room"})").empty()); // two share the name
	CHECK(error("start", "not json") == "request data is not a JSON object");

	CHECK(error("display_on", R"({"display":"lobby"})").empty());
	CHECK(error("display_off", R"({"display":"aa:02"})").empty());
	CHECK(error("location_off", R"({"location":"foyer"})").empty());
	CHECK(error("blank", "").empty());
	CHECK(error("status", "").empty());
	CHECK(b.calls.empty());
}
