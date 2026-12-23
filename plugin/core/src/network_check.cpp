// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/network_check.hpp"

#include <algorithm>
#include <cctype>

namespace airplay {

namespace {

Finding make(CheckId id, Severity s, const char *headline, const char *fix, bool add_by_ip)
{
	return Finding{id, s, headline, fix, add_by_ip};
}

// Nothing was found by any other route: no display in the dock, no reply.
bool nothing_seen(const NetworkFacts &f)
{
	return f.displays_found == 0 && f.mdns_replies <= 0;
}

} // namespace

std::vector<Finding> diagnose_network(const NetworkFacts &f)
{
	std::vector<Finding> all;

	if (f.os == HostOs::MacOS) {
		if (f.local_network_allowed == Tri::No) {
			all.push_back(make(CheckId::LocalNetwork, Severity::Problem,
					   "macOS blocks OBS from the local network, so no TV can be found.",
					   "Open System Settings > Privacy & Security > Local Network and turn on OBS.",
					   false));
		} else if (f.displays_found > 0 || f.mdns_replies > 0) {
			all.push_back(make(CheckId::LocalNetwork, Severity::Ok, "OBS can see the local network.", "",
					   false));
		} else if (f.mdns_replies == 0) {
			all.push_back(make(CheckId::LocalNetwork, Severity::Warning,
					   "No TV answered. macOS may be blocking OBS from the local network.",
					   "Open System Settings > Privacy & Security > Local Network and turn on OBS, "
					   "then restart OBS.",
					   false));
		} else {
			all.push_back(make(CheckId::LocalNetwork, Severity::Info,
					   "Could not tell if macOS lets OBS use the local network.",
					   "If no TV shows up, check System Settings > Privacy & Security > Local Network.",
					   false));
		}
	}

	if (f.os != HostOs::MacOS) {
		const bool win = f.os == HostOs::Windows;
		if (f.firewall_allows_receivers == Tri::No) {
			all.push_back(make(CheckId::Firewall, Severity::Problem,
					   "The firewall blocks the ports a TV uses to reply (UDP 60000-60099).",
					   win ? "Allow OBS through Windows Firewall, or add an inbound rule for UDP "
						 "60000-60099."
					       : "Allow inbound UDP 60000-60099 (for example: sudo ufw allow 60000:60099/udp).",
					   false));
		} else if (f.firewall_allows_receivers == Tri::Yes) {
			all.push_back(make(CheckId::Firewall, Severity::Ok,
					   "The firewall allows the ports a TV uses (UDP 60000-60099).", "", false));
		} else {
			all.push_back(make(CheckId::Firewall, Severity::Info, "Could not read the firewall rules.",
					   "If you use a firewall, allow inbound UDP 60000-60099.", false));
		}
	}

	if (f.os == HostOs::Windows) {
		if (f.network_private == Tri::No) {
			all.push_back(make(CheckId::NetworkProfile, Severity::Problem,
					   "Windows treats this network as Public, which hides your PC from TVs.",
					   "Open Settings > Network & internet, choose your connection, and set Network "
					   "profile type to Private.",
					   false));
		} else if (f.network_private == Tri::Yes) {
			all.push_back(make(CheckId::NetworkProfile, Severity::Ok, "Windows treats this network as Private.",
					   "", false));
		} else {
			all.push_back(make(CheckId::NetworkProfile, Severity::Info,
					   "Could not read the Windows network profile.",
					   "In Settings > Network & internet, make sure your connection is set to Private.",
					   false));
		}
	}

	if (f.mdns_replies > 0) {
		all.push_back(make(CheckId::Discovery, Severity::Ok, "Devices on this network answered the TV search.",
				   "", false));
	} else if (f.mdns_replies == 0) {
		all.push_back(make(CheckId::Discovery, f.displays_found > 0 ? Severity::Info : Severity::Problem,
				   "No device answered the TV search on this network.",
				   "Check the TV is on and on this same network, or add it by its IP address.", true));
	} else {
		all.push_back(make(CheckId::Discovery, Severity::Info, "The TV search was not run.", "", false));
	}

	if (f.vpn_active == Tri::Yes) {
		all.push_back(make(CheckId::Vpn, Severity::Warning,
				   "A VPN is active. It can send local traffic away from your network.",
				   "Turn the VPN off, or allow local network access in the VPN app, or add the TV by "
				   "its IP address.",
				   true));
	} else if (f.vpn_active == Tri::No) {
		all.push_back(make(CheckId::Vpn, Severity::Ok, "No VPN is active.", "", false));
	}

	if (f.ip_given) {
		if (f.same_subnet == Tri::No) {
			all.push_back(make(CheckId::Subnet, Severity::Problem,
					   "This PC and the TV are on different subnets. Discovery does not cross them.",
					   "Put both on the same network, or ask your network admin to route AirPlay "
					   "between them.",
					   true));
		} else if (f.same_subnet == Tri::Yes) {
			all.push_back(make(CheckId::Subnet, Severity::Ok, "This PC and the TV are on the same subnet.", "",
					   false));
		} else {
			all.push_back(make(CheckId::Subnet, Severity::Info,
					   "Could not compare this PC's network with the TV's address.", "", false));
		}
	}

	// Cannot be read from the PC, so only hint when nothing else was seen.
	if (nothing_seen(f) && f.on_wifi != Tri::No) {
		all.push_back(make(CheckId::WifiIsolation, Severity::Warning,
				   "On Wi-Fi, a guest network or client isolation stops devices from seeing each other.",
				   "Use the same non-guest network as the TV, turn off client isolation on the router, "
				   "or connect this PC by cable.",
				   false));
	}

	std::stable_sort(all.begin(), all.end(), [](const Finding &a, const Finding &b) {
		return static_cast<int>(a.severity) < static_cast<int>(b.severity);
	});
	return all;
}

bool parse_ipv4(const std::string &text, uint32_t &out)
{
	uint32_t value = 0;
	int parts = 0;
	size_t i = 0;
	while (i <= text.size()) {
		size_t start = i;
		uint32_t octet = 0;
		while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
			octet = octet * 10 + static_cast<uint32_t>(text[i] - '0');
			if (octet > 255)
				return false;
			++i;
		}
		if (i == start || i - start > 3)
			return false;
		value = (value << 8) | octet;
		++parts;
		if (i == text.size())
			break;
		if (text[i] != '.')
			return false;
		++i;
	}
	if (parts != 4)
		return false;
	out = value;
	return true;
}

Tri in_same_subnet(uint32_t ip, const std::vector<Ipv4Net> &local)
{
	if (local.empty())
		return Tri::Unknown;
	for (const Ipv4Net &net : local) {
		if (net.prefix < 0 || net.prefix > 32)
			continue;
		const uint32_t mask = net.prefix == 0 ? 0u : ~uint32_t{0} << (32 - net.prefix);
		if ((ip & mask) == (net.address & mask))
			return Tri::Yes;
	}
	return Tri::No;
}

} // namespace airplay
