// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// OBS hotkeys and obs-websocket vendor requests for Overflow. All logic is in
// airplay::RemoteControl (plugin/core); this file only connects it to OBS.
#pragma once

#include "airplay/remote_control.hpp"
#include "ui/dock-backend.hpp"

#include <obs.h>

#include <QObject>

#include <map>
#include <memory>
#include <mutex>
#include <string>

class RemoteGlue : public QObject {
	Q_OBJECT

public:
	// bindings_file: where the hotkey bindings are kept (obs_module_config_path).
	RemoteGlue(DockBackend &backend, std::string bindings_file, QObject *parent = nullptr);
	~RemoteGlue() override;

	// Call from obs_module_post_load: obs-websocket is loaded by then.
	void register_vendor();
	// Adds a hotkey pair for each saved display that has none yet and drops
	// the pairs of displays that are gone. UI thread.
	void sync_display_hotkeys();
	// Writes the bindings file. Called from the OBS frontend save callback and
	// when the plugin unloads.
	void save_bindings();

	// Rebuilds the status the websocket thread serves. UI thread.
	void refresh_snapshot();
	// The dock started or stopped the output: forget a pending Restore.
	void note_external_output_change() { control_->note_external_output_change(); }

	// Runs on the UI thread; used by the hotkeys and the websocket callbacks.
	airplay::RemoteResult run(const std::string &type, const std::string &request_json);

	// What a websocket worker may touch. The workers never wait for the UI
	// thread (obs-websocket stops its workers from the UI thread), so they read
	// the last status and queue actions. glue is cleared when the plugin unloads.
	struct Shared {
		std::mutex m;
		RemoteGlue *glue = nullptr;
		std::string snapshot;
	};

private:
	struct Hotkey {
		RemoteGlue *self = nullptr;
		obs_hotkey_id id = OBS_INVALID_HOTKEY_ID;
		std::string type;
		std::string request_json;
	};
	void add_hotkey(const std::string &key, const std::string &label, const std::string &type,
			const std::string &request_json);
	void remove_hotkey(const std::string &key);

	std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
	class Adapter;
	std::unique_ptr<Adapter> adapter_;
	std::unique_ptr<airplay::RemoteControl> control_;
	std::map<std::string, std::unique_ptr<Hotkey>> hotkeys_; // by stable key
	std::string bindings_file_;
	obs_data_t *bindings_ = nullptr; // key -> obs_data_array of bindings, as last loaded or saved
};
