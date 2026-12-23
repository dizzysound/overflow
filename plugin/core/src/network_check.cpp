// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/network_check.hpp"

#include <algorithm>
#include <cctype>

namespace airplay {

namespace {

Finding make(CheckId id, Severity s, const std::string &headline, const char *fix, bool add_by_ip)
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
					   win ? "Allow overflow-helper.exe through Windows Firewall, or add an inbound rule for UDP "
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
			// Public alone blocks nothing: the firewall result and what was seen decide.
			if (f.firewall_allows_receivers == Tri::Yes || !nothing_seen(f))
				all.push_back(make(CheckId::NetworkProfile, Severity::Info,
						   "Windows treats this network as Public.",
						   "No change is needed if your TV shows up.", false));
			else
				all.push_back(make(CheckId::NetworkProfile, Severity::Warning,
						   "Windows treats this network as Public, which can keep TVs from "
						   "reaching this PC.",
						   "Allow UDP 60000-60099 on Public networks, or if you trust this network, "
						   "set its profile to Private in Settings > Network & internet.",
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

	if (f.ip_given && f.tv_answers == Tri::Yes)
		all.push_back(make(CheckId::TvAddress, Severity::Ok, "The TV at that address answered.", "", false));
	else if (f.ip_given && f.tv_answers == Tri::No && f.tv_port > 0)
		all.push_back(make(CheckId::TvAddress, Severity::Warning,
				   "Nothing at that address accepted a connection on the receiver's port (" +
					   std::to_string(f.tv_port) + ").",
				   "Check the address, that the TV is on, and that AirPlay is turned on in its settings.",
				   false));
	else if (f.ip_given && f.tv_answers == Tri::No)
		// A guessed port: silence there does not show that the TV is off.
		all.push_back(make(CheckId::TvAddress, Severity::Warning,
				   "Nothing at that address answered on the usual AirPlay port (7000). Some receivers "
				   "use another port, so this does not prove that the TV is unreachable.",
				   "Check the address, that the TV is on, and that AirPlay is turned on. If it uses "
				   "another port, enter that port in Add by IP.",
				   false));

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

// Yes: every TV-facing network has its firewall off, or an enabled inbound allow
// rule for UDP 60000-60099 or for the helper that covers its category. No: the
// firewall is on and no such rule exists at all. Unknown: anything else, for
// example a rule that covers only some of the networks.
std::string windows_firewall_script(const std::string &helper_path)
{
	// PowerShell ends a single-quoted string at ' and at the typographic quotes
	// U+2018-U+201B; doubling each keeps it literal.
	std::string quoted;
	for (size_t i = 0; i < helper_path.size(); ++i) {
		if (helper_path[i] == '\'') {
			quoted += "''";
		} else if (helper_path.compare(i, 2, "\xE2\x80") == 0 && i + 2 < helper_path.size() &&
			   static_cast<unsigned char>(helper_path[i + 2]) >= 0x98 &&
			   static_cast<unsigned char>(helper_path[i + 2]) <= 0x9B) {
			const std::string mark = helper_path.substr(i, 3);
			quoted += mark + mark;
			i += 2;
		} else {
			quoted += helper_path[i];
		}
	}
	return "$helper = '" + quoted +
	       "'; "
	       "try { if ($cats.Count -eq 0) { 'UNKNOWN'; exit }; "
	       "$on = @(Get-NetFirewallProfile -PolicyStore ActiveStore | Where-Object { $_.Enabled -eq 'True' } | ForEach-Object { [string]$_.Name }); "
	       "$map = @{ 'Public'='Public'; 'Private'='Private'; 'DomainAuthenticated'='Domain' }; "
	       "$need = @($cats | ForEach-Object { $map[$_] } | Where-Object { $_ -and ($on -contains $_) }); "
	       "if ($need.Count -eq 0) { 'YES'; exit }; "
	       "$hit = @(); $scoped = $false; "
	       "foreach ($x in (Get-NetFirewallRule -PolicyStore ActiveStore -Direction Inbound -Enabled True)) { "
	       "$p = $x | Get-NetFirewallPortFilter; "
	       "$app = [string](($x | Get-NetFirewallApplicationFilter).Program); "
	       "$appAny = ($app -eq 'Any' -or $app -eq ''); "
	       "$isHelper = ([Environment]::ExpandEnvironmentVariables($app).Replace('/', '\\') -ieq $helper); "
	       // A rule for another program, or for an old copy of the helper, says nothing.
	       "if (-not ($appAny -or $isHelper)) { continue }; "
	       "$udp = ($p.Protocol -eq 'UDP' -or $p.Protocol -eq 'Any'); "
	       "$ports = ($p.LocalPort -join ','); "
	       "$portHit = $udp -and ($ports -match '60000-60099'); "
	       "$anyPort = $udp -and ($ports -eq 'Any'); "
	       "$appHit = $isHelper -and $anyPort; "
	       "if (-not ($portHit -or $anyPort)) { continue }; "
	       "if ($x.Action -ne 'Allow') { 'UNKNOWN'; exit }; "
	       "if (-not ($portHit -or $appHit)) { continue }; "
	       "$remote = [string](($x | Get-NetFirewallAddressFilter).RemoteAddress); "
	       "if ($remote -ne 'Any') { $scoped = $true; continue }; "
	       "$hit += $x }; "
	       "if ($hit.Count -eq 0) { if ($scoped) { 'UNKNOWN' } else { 'NO' }; exit }; "
	       "foreach ($n in $need) { $ok = $false; foreach ($x in $hit) { "
	       "$pr = [string]$x.Profile; if ($pr -match 'Any' -or $pr -match $n) { $ok = $true } }; "
	       "if (-not $ok) { 'UNKNOWN'; exit } }; "
	       "'YES' } "
	       "catch { 'UNKNOWN' }";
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
