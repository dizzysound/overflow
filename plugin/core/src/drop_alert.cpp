// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/drop_alert.hpp"

#include <algorithm>

namespace airplay {

namespace {

constexpr const char *kSkipState = "off on this scene";

// A refused or unanswered connection reaches us as a raw socket error (Unix or
// Windows wording). Say it in plain words. Only the helper's connect stage
// counts, and never with an HTTP status: there the receiver did answer, and its
// own words matter (a rejection). Anything else passes through.
std::string plain_reason(const std::string &text)
{
	const auto has = [&](const char *s) { return text.find(s) != std::string::npos; };
	if (!has("connect to ") || has("HTTP "))
		return text;
	if (has("connection refused") || has("actively refused"))
		return "the TV refused the connection. Check that AirPlay is on.";
	if (has("i/o timeout") || has("timed out") || has("did not properly respond") || has("deadline exceeded"))
		return "the TV did not answer. Check its power and network.";
	return text;
}

std::string status_of(const DisplayRow &row)
{
	std::string text = row.status_tooltip.empty() ? row.state : row.status_tooltip;
	std::replace(text.begin(), text.end(), '\n', ' ');
	if (text.empty())
		text = "no status from the helper";
	return text;
}

} // namespace

std::vector<DroppedDisplay> DropTracker::update(const std::vector<DisplayRow> &rows, bool running,
					       DropClock::time_point now)
{
	std::vector<DroppedDisplay> fresh;
	running_ = running;
	live_ = 0;
	total_ = 0;
	std::vector<DroppedDisplay> dropped;
	std::vector<DroppedDisplay> reconnecting;
	std::set<std::string> seen;

	if (running) {
		for (const DisplayRow &row : rows) {
			if (!row.enabled)
				continue;
			seen.insert(row.device_id);
			if (row.state == kSkipState) {
				// Off by the operator's own scene choice: not a drop, not counted.
				// It starts again from "connecting" when the scene changes.
				was_live_.erase(row.device_id);
				planned_.erase(row.device_id);
				continue;
			}
			++total_;
			const bool live = row.state == "live"; // a ceiling warning turns the light yellow, not the state
			auto planned = planned_.find(row.device_id);
			if (live) {
				++live_;
				was_live_.insert(row.device_id);
				// Still live right after the note: the restart has not begun. Keep the
				// notice until the row has left live and come back.
				if (planned != planned_.end() &&
				    (planned->second.left_live || now - planned->second.since > kPlannedReconnectLimit))
					planned_.erase(planned);
				continue;
			}
			if (planned != planned_.end()) {
				planned->second.left_live = true;
				if (now - planned->second.since <= kPlannedReconnectLimit) {
					reconnecting.push_back(planned->second.display);
					continue;
				}
				planned_.erase(planned); // the reconnect never finished: now a drop
			}
			if (was_live_.count(row.device_id) == 0)
				continue; // never came up this run: still connecting or waiting for a code
			const std::string status = status_of(row);
			DroppedDisplay d{row.device_id, row.display_name, plain_reason(status), status};
			dropped.push_back(d);
			const bool known = std::any_of(dropped_.begin(), dropped_.end(), [&](const DroppedDisplay &o) {
				return o.device_id == d.device_id;
			});
			if (!known)
				fresh.push_back(d);
		}
	}
	// Forget displays that are gone, disabled, or whose output stopped.
	for (auto it = was_live_.begin(); it != was_live_.end();)
		it = seen.count(*it) ? std::next(it) : was_live_.erase(it);
	for (auto it = planned_.begin(); it != planned_.end();)
		it = seen.count(it->first) ? std::next(it) : planned_.erase(it);
	dropped_ = std::move(dropped);
	reconnecting_ = std::move(reconnecting);
	return fresh;
}

void DropTracker::note_planned_reconnect(const std::string &device_id, const std::string &display_name,
					 const std::string &detail, DropClock::time_point now)
{
	planned_[device_id] = Planned{DroppedDisplay{device_id, display_name, detail, detail}, now, false};
}

std::string DropTracker::count_text() const
{
	if (!running_ || total_ == 0)
		return std::string();
	return std::to_string(live_) + " of " + std::to_string(total_) + (total_ == 1 ? " display live" : " displays live");
}

std::string DropTracker::banner_text() const
{
	std::string out;
	for (const DroppedDisplay &d : dropped_)
		out += d.display_name + " stopped getting the stream: " + d.reason + "\n";
	for (const DroppedDisplay &d : reconnecting_)
		out += d.display_name + " is reconnecting: " + d.reason + "\n";
	if (!out.empty())
		out.pop_back();
	return out;
}

} // namespace airplay
