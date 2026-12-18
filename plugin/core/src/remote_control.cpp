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

RemoteResult fail(const std::string &error)
{
	RemoteResult r;
	r.ok = false;
	r.error = error;
	r.json = nlohmann::json{{"success", false}, {"error", error}}.dump();
	return r;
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
		backend_.user_stop();
	}
	return state_result(true);
}

RemoteResult RemoteControl::restore()
{
	if (blanked_) {
		blanked_ = false;
		backend_.user_start();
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
	backend_.user_start();
	return state_result(true);
}

RemoteResult RemoteControl::stop_all()
{
	blanked_ = false;
	backend_.user_stop();
	return state_result(true);
}

RemoteResult RemoteControl::set_display(const std::string &display, bool enabled)
{
	if (display.empty())
		return fail("missing display");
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
			return fail("more than one display is named \"" + display + "\"; use its id");
	}
	if (!found)
		return fail("no display \"" + display + "\"");
	backend_.set_display_enabled(found->device_id, enabled);
	return state_result(true);
}

RemoteResult RemoteControl::set_location(const std::string &location, bool enabled)
{
	if (location.empty())
		return fail("missing location");
	const std::string want = lower(location);
	bool any = false;
	std::string exact;
	for (const DisplayRow &row : backend_.rows()) {
		if (lower(row.location) == want) {
			any = true;
			exact = row.location;
		}
	}
	if (!any)
		return fail("no location \"" + location + "\"");
	backend_.set_location_enabled(exact, enabled);
	return state_result(true);
}

RemoteResult RemoteControl::handle(const std::string &type, const std::string &request_json)
{
	nlohmann::json req = nlohmann::json::object();
	if (!request_json.empty()) {
		req = nlohmann::json::parse(request_json, nullptr, false);
		if (req.is_discarded() || !(req.is_object() || req.is_null()))
			return fail("request data is not a JSON object");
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
	return fail("unknown request \"" + type + "\"");
}

} // namespace airplay
