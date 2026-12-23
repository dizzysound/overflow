// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The actions a Stream Deck, Companion or OBS hotkey can run: blank and
// restore, start and stop all, and per-display or per-location on and off.
// One handler serves both the hotkeys and the obs-websocket vendor requests,
// so they cannot drift apart. No OBS and no Qt; runs on the UI thread.
#pragma once

#include "airplay/viewmodel.hpp"

#include <string>
#include <vector>

namespace airplay {

// What the handler needs from the controller.
class RemoteBackend {
public:
	virtual ~RemoteBackend() = default;
	virtual std::vector<DisplayRow> rows() const = 0;
	virtual bool running() const = 0; // the output is on (or wanted on)
	virtual void user_start() = 0;
	virtual void user_stop() = 0;
	virtual void set_display_enabled(const std::string &device_id, bool enabled) = 0;
	virtual void set_location_enabled(const std::string &location, bool enabled) = 0;
};

struct RemoteResult {
	bool ok = false;
	std::string error; // empty when ok
	std::string json;  // the response body, always a JSON object
};

class RemoteControl {
public:
	explicit RemoteControl(RemoteBackend &backend) : backend_(backend) {}

	// Blank: stops sending to every TV and remembers that Overflow was on.
	// The helper has no pause command, so the TVs' sessions end. Restore
	// starts again only if Blank stopped it. Blanking when already stopped
	// does nothing, and a second Blank keeps the first one's memory.
	RemoteResult blank();
	RemoteResult restore();
	RemoteResult toggle_blank();
	// Start and Stop clear the Blank memory.
	RemoteResult start_all();
	RemoteResult stop_all();
	// display: a device id or a display name, any case. Names that match two
	// displays are an error; use the id.
	RemoteResult set_display(const std::string &display, bool enabled);
	RemoteResult set_location(const std::string &location, bool enabled);
	RemoteResult status() const;

	// A vendor request: type is "blank", "restore", "toggle_blank", "start",
	// "stop", "display_on", "display_off", "location_on", "location_off" or
	// "status". request_json is the request data ("" or "{}" when none); the
	// display and location requests read {"display": ...} / {"location": ...}.
	RemoteResult handle(const std::string &type, const std::string &request_json);

	// The output was started or stopped by something other than this class
	// (the dock). A pending Restore is forgotten: the operator chose the state.
	void note_external_output_change()
	{
		if (!acting_)
			blanked_ = false;
	}

	bool blanked() const { return blanked_; }

private:
	RemoteResult state_result(bool ok, const std::string &error = std::string()) const;
	RemoteBackend &backend_;
	RemoteResult reject(const std::string &error) const { return state_result(false, error); }
	bool blanked_ = false;
	bool acting_ = false; // inside one of our own start or stop calls
};

// Why RemoteControl::handle would refuse this request, judged against a status
// body it produced earlier; empty if it would accept it. Changes nothing, so a
// thread that may not touch the backend can answer a bad request at once.
std::string request_error(const std::string &type, const std::string &request_json, const std::string &status_json);

} // namespace airplay
