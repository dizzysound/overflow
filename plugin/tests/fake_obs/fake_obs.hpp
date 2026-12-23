// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// What a test does to the fake OBS.
#pragma once

#include <string>
#include <vector>

namespace fake_obs {

// The user sets the keys of a hotkey (empty: cleared).
void bind(const std::string &hotkey_name, const std::vector<std::string> &keys);
// The keys OBS holds for a registered hotkey.
std::vector<std::string> bound(const std::string &hotkey_name);
// The frontend save callback, as on a Settings save and at quit.
void save();
// obs_shutdown: every hotkey is freed; plugins are unloaded after this.
void free_hotkeys();
// A new OBS process.
void reset();

} // namespace fake_obs
