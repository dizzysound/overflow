// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// What the dock needs from the plugin. Controller implements it; the UI
// smoke tests use a fake. No OBS or Qt types here.
#pragma once

#include "airplay/settings.hpp"
#include "airplay/viewmodel.hpp"

#include <string>
#include <vector>

class DockBackend {
public:
	virtual ~DockBackend() = default;

	virtual std::vector<airplay::DisplayRow> rows() const = 0;
	virtual std::vector<airplay::DisplayGroup> groups() const = 0;
	virtual std::vector<std::string> locations() const = 0;
	virtual const airplay::Settings &settings() const = 0;
	virtual bool running() const = 0;
	virtual std::string status_text() const = 0;
	// "2 of 3 displays live"; empty when the output is stopped.
	virtual std::string count_text() const = 0;
	// One line per display that dropped (with the reason) or is reconnecting;
	// empty when all is well.
	virtual std::string drop_banner() const = 0;
	// True when the banner is only a planned reconnect, not a drop.
	virtual bool drop_banner_is_notice() const = 0;
	virtual std::vector<std::string> available_encoders() const = 0;
	// OBS's scene names in the current scene collection, in OBS's order.
	virtual std::vector<std::string> scene_names() const = 0;
	virtual bool can_remember_passwords() const = 0;
	// Where overflow-helper runs from; empty when there is none.
	virtual std::string helper_path() const { return {}; }
	// A plain-text diagnostics report: plugin version and time, helper and
	// output status, global settings, each display's summary, and the
	// recent log lines. Never includes a password or a password_protected
	// blob; those show as "password: saved" or "password: none".
	virtual std::string diagnostics_report() const = 0;
	// The running plugin's version, for the update check ("0.3.0").
	virtual std::string plugin_version() const = 0;

	virtual void set_display_enabled(const std::string &device_id, bool enabled) = 0;
	// Selects or deselects every display in a location at once.
	virtual void set_location_enabled(const std::string &location, bool enabled) = 0;
	virtual void rename_display(const std::string &device_id, const std::string &name) = 0;
	virtual void update_display(const airplay::DisplaySettings &display) = 0;
	virtual void update_global(const airplay::GlobalSettings &global) = 0;
	virtual void add_display(const std::string &name, const std::string &ip, int port, const std::string &location) = 0;
	virtual void user_start() = 0;
	virtual void user_stop() = 0;
	virtual void restart_display(const std::string &device_id) = 0;
	virtual void reconnect_display(const std::string &device_id) = 0;
	// Clears the stored pairing and saved password only (helper `forget`
	// command); the display stays in the list and its settings survive.
	virtual void forget_display(const std::string &device_id) = 0;
	// Removes the display's settings entry entirely. If it was enabled, it
	// drops out of the next selection sent to the helper.
	virtual void remove_display(const std::string &device_id) = 0;
	// Clears the saved (and in-memory cached) AirPlay password without
	// touching the pairing.
	virtual void forget_password(const std::string &device_id) = 0;
	// The per-display sync test: a test picture with a flash and a matching
	// click, sent to this display only. start returns false, and the status says
	// why, when the display is not live or the helper cannot run it.
	virtual bool start_sync_test(const std::string &device_id) = 0;
	virtual void stop_sync_test(const std::string &device_id) = 0;
	virtual airplay::SyncTestStatus sync_test_status(const std::string &device_id) const = 0;
	// The TV delay in use for the display, and how to change it.
	virtual std::string sync_test_delay_text(const std::string &device_id) const = 0;
	// value empty = the operator cancelled the prompt.
	virtual void answer_credential(const std::string &device_id, const std::string &value, bool remember) = 0;
};
