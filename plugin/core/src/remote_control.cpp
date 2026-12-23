// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/remote_control.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace airplay {
namespace {

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return s;
}

} // namespace

RemoteResult RemoteControl::state_result(bool ok, const std::string &error) const
{
	nlohmann::json j;
	j["success"] = ok;
	if (!error.empty())
		j["error"] = error;
	j["running"] = backend_.running();
	j["blanked"] = blanked_;
	nlohmann::json displays = nlohmann::json::array();
	for (const DisplayRow &row : backend_.rows()) {
		displays.push_back({{"id", row.device_id},
				    {"name", row.display_name},
				    {"location", row.location},
				    {"enabled", row.enabled},
				    {"state", row.state}});
	}
	j["displays"] = displays;
	RemoteResult r;
	r.ok = ok;
	r.error = error;
	r.json = j.dump();
	return r;
}

RemoteResult RemoteControl::status() const
{
	return state_result(true);
}

RemoteResult RemoteControl::blank()
{
	if (backend_.running()) {
		blanked_ = true;
		acting_ = true;
		backend_.user_stop();
		acting_ = false;
	}
	return state_result(true);
}

RemoteResult RemoteControl::restore()
{
	if (blanked_) {
		blanked_ = false;
		acting_ = true;
		backend_.user_start();
		acting_ = false;
	}
	return state_result(true);
}

RemoteResult RemoteControl::toggle_blank()
{
	return blanked_ ? restore() : blank();
}

RemoteResult RemoteControl::start_all()
{
	blanked_ = false;
	acting_ = true;
	backend_.user_start();
	acting_ = false;
	return state_result(true);
}

RemoteResult RemoteControl::stop_all()
{
	blanked_ = false;
	acting_ = true;
	backend_.user_stop();
	acting_ = false;
	return state_result(true);
}

RemoteResult RemoteControl::set_display(const std::string &display, bool enabled)
{
	if (display.empty())
		return reject("missing display");
	const std::string want = lower(display);
	const std::vector<DisplayRow> rows = backend_.rows();
	const DisplayRow *found = nullptr;
	// An id match wins; names are matched only when no id does.
	for (const DisplayRow &row : rows)
		if (lower(row.device_id) == want)
			found = &row;
	if (!found) {
		int matches = 0;
		for (const DisplayRow &row : rows) {
			if (lower(row.display_name) == want) {
				found = &row;
				++matches;
			}
		}
		if (matches > 1)
			return reject("more than one display is named \"" + display + "\"; use its id");
	}
	if (!found)
		return reject("no display \"" + display + "\"");
	backend_.set_display_enabled(found->device_id, enabled);
	return state_result(true);
}

RemoteResult RemoteControl::set_location(const std::string &location, bool enabled)
{
	if (location.empty())
		return reject("missing location");
	const std::string want = lower(location);
	std::vector<std::string> spellings; // distinct spellings that match, ignoring case
	bool exact_found = false;
	for (const DisplayRow &row : backend_.rows()) {
		if (row.location == location)
			exact_found = true;
		if (lower(row.location) == want &&
		    std::find(spellings.begin(), spellings.end(), row.location) == spellings.end())
			spellings.push_back(row.location);
	}
	std::string exact = location;
	if (!exact_found) {
		if (spellings.empty())
			return reject("no location \"" + location + "\"");
		if (spellings.size() > 1)
			return reject("more than one location matches \"" + location + "\"; use the exact spelling");
		exact = spellings.front();
	}
	backend_.set_location_enabled(exact, enabled);
	return state_result(true);
}

RemoteResult RemoteControl::handle(const std::string &type, const std::string &request_json)
{
	nlohmann::json req = nlohmann::json::object();
	if (!request_json.empty()) {
		req = nlohmann::json::parse(request_json, nullptr, false);
		if (req.is_discarded() || !(req.is_object() || req.is_null()))
			return reject("request data is not a JSON object");
		if (req.is_null())
			req = nlohmann::json::object();
	}
	auto text = [&](const char *key) {
		auto it = req.find(key);
		return (it != req.end() && it->is_string()) ? it->get<std::string>() : std::string();
	};
	if (type == "status")
		return status();
	if (type == "blank")
		return blank();
	if (type == "restore")
		return restore();
	if (type == "toggle_blank")
		return toggle_blank();
	if (type == "start")
		return start_all();
	if (type == "stop")
		return stop_all();
	if (type == "display_on" || type == "display_off")
		return set_display(text("display"), type == "display_on");
	if (type == "location_on" || type == "location_off")
		return set_location(text("location"), type == "location_on");
	return reject("unknown request \"" + type + "\"");
}

namespace {

// The displays of a status body; every change is ignored.
struct SnapshotBackend : RemoteBackend {
	std::vector<DisplayRow> rows_;
	std::vector<DisplayRow> rows() const override { return rows_; }
	bool running() const override { return false; }
	void user_start() override {}
	void user_stop() override {}
	void set_display_enabled(const std::string &, bool) override {}
	void set_location_enabled(const std::string &, bool) override {}
};

} // namespace

std::string request_error(const std::string &type, const std::string &request_json, const std::string &status_json)
{
	SnapshotBackend snapshot;
	const nlohmann::json status = nlohmann::json::parse(status_json, nullptr, false);
	if (status.is_object()) {
		for (const nlohmann::json &d : status.value("displays", nlohmann::json::array())) {
			DisplayRow row;
			row.device_id = d.value("id", "");
			row.display_name = d.value("name", "");
			row.location = d.value("location", "");
			snapshot.rows_.push_back(row);
		}
	}
	return RemoteControl(snapshot).handle(type, request_json).error;
}

} // namespace airplay
