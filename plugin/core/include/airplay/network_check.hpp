// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// "Can't see my TV?": turns what the probes read about this PC's network into
// plain results, each with a one-line fix. Pure logic; the probes live in the
// plugin and only read, they change no setting.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace airplay {

enum class HostOs { MacOS, Windows, Linux };
enum class Tri { Unknown, No, Yes };

struct NetworkFacts {
	HostOs os = HostOs::Linux;
	// Windows: the active network is Private or Domain (Yes) or Public (No).
	Tri network_private = Tri::Unknown;
	// Windows and Linux: inbound UDP 60000-60099 is allowed.
	Tri firewall_allows_receivers = Tri::Unknown;
	// macOS: Local Network access is on for OBS. macOS gives no way to read this.
	Tri local_network_allowed = Tri::Unknown;
	Tri vpn_active = Tri::Unknown;
	Tri on_wifi = Tri::Unknown;
	// How many hosts answered the discovery query just now; -1 = not probed.
	int mdns_replies = -1;
	// Displays already in the dock.
	int displays_found = 0;
	// Only when the user gave the TV's address.
	bool ip_given = false;
	Tri same_subnet = Tri::Unknown;
	// The given address accepted a connection on the port that was tried.
	Tri tv_answers = Tri::Unknown;
	// The receiver's known port at that address; 0 = none known, so the usual
	// AirPlay port (7000) was tried.
	int tv_port = 0;
};

enum class CheckId { LocalNetwork, Firewall, NetworkProfile, Discovery, Vpn, Subnet, WifiIsolation, TvAddress };
enum class Severity { Problem, Warning, Info, Ok };

struct Finding {
	CheckId id;
	Severity severity;
	std::string headline; // what was found, in plain words
	std::string fix;      // one line: what to do (empty for Ok)
	bool add_by_ip_helps; // adding the TV by address can work around it
};

// One finding per check that applies to this OS and these facts. Problems
// first, then warnings, info and Ok, each group in check order.
std::vector<Finding> diagnose_network(const NetworkFacts &facts);

struct Ipv4Net {
	uint32_t address;
	int prefix; // 0-32
};

bool parse_ipv4(const std::string &text, uint32_t &out);

// Yes if `ip` is inside any of `local`; No if it is in none; Unknown if
// `local` is empty.
Tri in_same_subnet(uint32_t ip, const std::vector<Ipv4Net> &local);

// The PowerShell that decides whether Windows Firewall lets the TV's replies
// reach `helper_path` (the running overflow-helper.exe, native separators).
// The caller sets $cats to the network categories first. Prints YES, NO or
// UNKNOWN. A program rule counts only when it names that exact file.
std::string windows_firewall_script(const std::string &helper_path);

} // namespace airplay
