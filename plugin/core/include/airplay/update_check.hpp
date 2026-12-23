// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The logic behind the in-app update notice: version compare, picking the
// newest release from GitHub's releases JSON, and the skip / later / daily
// check rules. No network and no Qt here; the dock does the HTTPS request.
#pragma once

#include <cstdint>
#include <string>

namespace airplay {

struct Version {
	int major = 0;
	int minor = 0;
	int patch = 0;
	std::string pre; // semver pre-release part ("beta.1"); empty = a stable release
};

// Accepts "1.2.3", "v1.2.3", "1.2.3-beta.1" (build metadata after "+" is
// ignored). Returns false for anything else.
bool parse_version(const std::string &text, Version *out);
// Semver precedence: <0, 0, >0. A pre-release sorts below its release.
int compare_versions(const Version &a, const Version &b);

struct ReleaseInfo {
	std::string version; // without a leading "v"
	std::string notes;   // the release body (markdown)
	std::string page_url; // the release's GitHub page
	bool prerelease = false;
};

// `releases_json` is the reply of GET /repos/<owner>/<repo>/releases. Drafts
// are ignored; pre-releases only when include_beta. Returns the highest
// version, or false if none (or the text is not usable).
bool pick_latest_release(const std::string &releases_json, bool include_beta, ReleaseInfo *out);

// The page_url is only opened when it is an https://github.com/ address.
bool is_trusted_release_url(const std::string &url);

// True when an automatic check may run now: auto-check is on and the last
// check was at least a day ago (or never, or the clock went back).
bool update_check_due(bool auto_check, int64_t now_unix, int64_t last_check_unix);

// True when the banner shows: `release` is newer than `current`, and is
// neither the skipped version nor the one the user put off with "Later" this
// OBS session.
bool update_banner_visible(const Version &current, const ReleaseInfo &release, const std::string &skipped_version,
			   const std::string &later_version);

} // namespace airplay
