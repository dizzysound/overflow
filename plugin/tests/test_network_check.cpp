// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/network_check.hpp"

#include <doctest/doctest.h>

#ifdef _WIN32
#include <cstdlib>
#include <filesystem>
#include <fstream>
#endif

using namespace airplay;

namespace {

const Finding *find(const std::vector<Finding> &v, CheckId id)
{
	for (const Finding &f : v)
		if (f.id == id)
			return &f;
	return nullptr;
}

NetworkFacts silent(HostOs os)
{
	NetworkFacts f;
	f.os = os;
	f.mdns_replies = 0;
	return f;
}

} // namespace

TEST_CASE("macOS with no answer points at Local Network access")
{
	auto r = diagnose_network(silent(HostOs::MacOS));
	const Finding *f = find(r, CheckId::LocalNetwork);
	REQUIRE(f);
	CHECK(f->severity == Severity::Warning);
	CHECK(f->fix.find("Local Network") != std::string::npos);
	CHECK(find(r, CheckId::Firewall) == nullptr);
	CHECK(find(r, CheckId::NetworkProfile) == nullptr);
}

TEST_CASE("macOS: replies or displays prove Local Network access works")
{
	NetworkFacts f = silent(HostOs::MacOS);
	f.mdns_replies = 3;
	CHECK(find(diagnose_network(f), CheckId::LocalNetwork)->severity == Severity::Ok);
	f.mdns_replies = 0;
	f.displays_found = 1;
	CHECK(find(diagnose_network(f), CheckId::LocalNetwork)->severity == Severity::Ok);
}

TEST_CASE("macOS: probe not run gives info, not a problem")
{
	NetworkFacts f;
	f.os = HostOs::MacOS;
	CHECK(find(diagnose_network(f), CheckId::LocalNetwork)->severity == Severity::Info);
}

TEST_CASE("firewall result per OS")
{
	NetworkFacts f = silent(HostOs::Windows);
	f.firewall_allows_receivers = Tri::No;
	auto w = diagnose_network(f);
	CHECK(find(w, CheckId::Firewall)->severity == Severity::Problem);
	CHECK(find(w, CheckId::Firewall)->fix.find("Windows Firewall") != std::string::npos);
	f.os = HostOs::Linux;
	auto l = diagnose_network(f);
	CHECK(find(l, CheckId::Firewall)->fix.find("ufw") != std::string::npos);
	f.firewall_allows_receivers = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::Firewall)->severity == Severity::Ok);
	f.firewall_allows_receivers = Tri::Unknown;
	CHECK(find(diagnose_network(f), CheckId::Firewall)->severity == Severity::Info);
}

TEST_CASE("Windows Public profile is context unless nothing gets through; Linux has no profile check")
{
	NetworkFacts f = silent(HostOs::Windows);
	f.network_private = Tri::No;
	CHECK(find(diagnose_network(f), CheckId::NetworkProfile)->severity == Severity::Warning);
	f.firewall_allows_receivers = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::NetworkProfile)->severity == Severity::Info);
	f.firewall_allows_receivers = Tri::Unknown;
	f.mdns_replies = 2;
	CHECK(find(diagnose_network(f), CheckId::NetworkProfile)->severity == Severity::Info);
	f.network_private = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::NetworkProfile)->severity == Severity::Ok);
	f.os = HostOs::Linux;
	CHECK(find(diagnose_network(f), CheckId::NetworkProfile) == nullptr);
}

TEST_CASE("discovery silence is a problem only when the dock is also empty")
{
	NetworkFacts f = silent(HostOs::Linux);
	auto r = diagnose_network(f);
	CHECK(find(r, CheckId::Discovery)->severity == Severity::Problem);
	CHECK(find(r, CheckId::Discovery)->add_by_ip_helps);
	f.displays_found = 2;
	CHECK(find(diagnose_network(f), CheckId::Discovery)->severity == Severity::Info);
	f.mdns_replies = 4;
	CHECK(find(diagnose_network(f), CheckId::Discovery)->severity == Severity::Ok);
	f.mdns_replies = -1;
	CHECK(find(diagnose_network(f), CheckId::Discovery)->severity == Severity::Info);
}

TEST_CASE("VPN")
{
	NetworkFacts f = silent(HostOs::Linux);
	f.vpn_active = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::Vpn)->severity == Severity::Warning);
	CHECK(find(diagnose_network(f), CheckId::Vpn)->add_by_ip_helps);
	f.vpn_active = Tri::No;
	CHECK(find(diagnose_network(f), CheckId::Vpn)->severity == Severity::Ok);
	f.vpn_active = Tri::Unknown;
	CHECK(find(diagnose_network(f), CheckId::Vpn) == nullptr);
}

TEST_CASE("subnet check runs only when an address was given")
{
	NetworkFacts f = silent(HostOs::Linux);
	f.same_subnet = Tri::No;
	CHECK(find(diagnose_network(f), CheckId::Subnet) == nullptr);
	f.ip_given = true;
	CHECK(find(diagnose_network(f), CheckId::Subnet)->severity == Severity::Problem);
	f.same_subnet = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::Subnet)->severity == Severity::Ok);
	f.same_subnet = Tri::Unknown;
	CHECK(find(diagnose_network(f), CheckId::Subnet)->severity == Severity::Info);
}

TEST_CASE("Wi-Fi isolation hint only when nothing was seen and not on a cable")
{
	NetworkFacts f = silent(HostOs::Linux);
	f.on_wifi = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::WifiIsolation));
	f.on_wifi = Tri::Unknown;
	CHECK(find(diagnose_network(f), CheckId::WifiIsolation));
	f.on_wifi = Tri::No;
	CHECK(find(diagnose_network(f), CheckId::WifiIsolation) == nullptr);
	f.on_wifi = Tri::Yes;
	f.mdns_replies = 2;
	CHECK(find(diagnose_network(f), CheckId::WifiIsolation) == nullptr);
	f.mdns_replies = 0;
	f.displays_found = 1;
	CHECK(find(diagnose_network(f), CheckId::WifiIsolation) == nullptr);
}

TEST_CASE("findings are ordered problems first and every non-Ok has a fix")
{
	NetworkFacts f = silent(HostOs::Windows);
	f.firewall_allows_receivers = Tri::No;
	f.network_private = Tri::Yes;
	f.vpn_active = Tri::No;
	f.on_wifi = Tri::Yes;
	auto r = diagnose_network(f);
	for (size_t i = 1; i < r.size(); ++i)
		CHECK(static_cast<int>(r[i - 1].severity) <= static_cast<int>(r[i].severity));
	CHECK(r.front().severity == Severity::Problem);
	for (const Finding &x : r)
		if (x.severity == Severity::Problem || x.severity == Severity::Warning)
			CHECK_FALSE(x.fix.empty());
}

TEST_CASE("parse_ipv4")
{
	uint32_t v = 0;
	CHECK(parse_ipv4("192.168.1.20", v));
	CHECK(v == 0xC0A80114u);
	CHECK_FALSE(parse_ipv4("192.168.1", v));
	CHECK_FALSE(parse_ipv4("192.168.1.256", v));
	CHECK_FALSE(parse_ipv4("192.168.1.2.3", v));
	CHECK_FALSE(parse_ipv4("a.b.c.d", v));
	CHECK_FALSE(parse_ipv4("", v));
	CHECK_FALSE(parse_ipv4("1..2.3", v));
	CHECK_FALSE(parse_ipv4("192.168.1.20 ", v));
}

TEST_CASE("in_same_subnet")
{
	uint32_t pc = 0, tv_same = 0, tv_other = 0;
	REQUIRE(parse_ipv4("192.168.1.10", pc));
	REQUIRE(parse_ipv4("192.168.1.200", tv_same));
	REQUIRE(parse_ipv4("192.168.2.5", tv_other));
	std::vector<Ipv4Net> local{{pc, 24}};
	CHECK(in_same_subnet(tv_same, local) == Tri::Yes);
	CHECK(in_same_subnet(tv_other, local) == Tri::No);
	local[0].prefix = 16;
	CHECK(in_same_subnet(tv_other, local) == Tri::Yes);
	CHECK(in_same_subnet(tv_other, {}) == Tri::Unknown);
	local[0].prefix = 0;
	CHECK(in_same_subnet(tv_other, local) == Tri::Yes);
	local[0].prefix = 33; // bad entry is skipped
	CHECK(in_same_subnet(tv_other, local) == Tri::No);
}

TEST_CASE("the TV's own address is reported only from a connection to it")
{
	NetworkFacts f = silent(HostOs::Linux);
	f.mdns_replies = 3; // other devices answering says nothing about this TV
	f.ip_given = true;
	f.same_subnet = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::TvAddress) == nullptr);
	f.tv_answers = Tri::No;
	CHECK(find(diagnose_network(f), CheckId::TvAddress)->severity == Severity::Warning);
	f.tv_answers = Tri::Yes;
	CHECK(find(diagnose_network(f), CheckId::TvAddress)->severity == Severity::Ok);
}

TEST_CASE("firewall script quotes the helper path")
{
	const std::string s = windows_firewall_script("C:\\Users\\O'Brien\\overflow-helper.exe");
	CHECK(s.rfind("$helper = 'C:\\Users\\O''Brien\\overflow-helper.exe'; ", 0) == 0);
}

#ifdef _WIN32
namespace {

// Runs the real script in PowerShell against stand-in firewall cmdlets (a
// function takes precedence over a cmdlet), so no firewall is read or changed.
std::string firewall_answer(const std::string &helper, const std::string &program, const std::string &ports)
{
	const auto dir = std::filesystem::temp_directory_path();
	const auto script = dir / "overflow-fw-test.ps1";
	const auto out = dir / "overflow-fw-test.txt";
	std::ofstream(script)
		<< "function Get-NetFirewallProfile { [pscustomobject]@{ Name='Public'; Enabled='True' } }\n"
		<< "function Get-NetFirewallRule { [pscustomobject]@{ Action='Allow'; Profile='Any' } }\n"
		<< "function Get-NetFirewallPortFilter { process { [pscustomobject]@{ Protocol='UDP'; LocalPort='" << ports
		<< "' } } }\n"
		<< "function Get-NetFirewallApplicationFilter { process { [pscustomobject]@{ Program='" << program
		<< "' } } }\n"
		<< "function Get-NetFirewallAddressFilter { process { [pscustomobject]@{ RemoteAddress='Any' } } }\n"
		<< "$cats = @('Public'); " << windows_firewall_script(helper) << "\n";
	const std::string cmd = "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" +
				script.string() + "\" > \"" + out.string() + "\"";
	REQUIRE(std::system(cmd.c_str()) == 0);
	std::string word;
	std::ifstream(out) >> word;
	return word;
}

} // namespace

TEST_CASE("Windows firewall rules count only for the running helper")
{
	const std::string now = "C:\\obs\\overflow-helper.exe";
	const std::string old = "C:\\old\\overflow-helper.exe";
	for (const char *ports : {"60000-60099", "Any"}) {
		CHECK(firewall_answer(now, now, ports) == "YES");
		CHECK(firewall_answer(now, old, ports) == "NO");
	}
	CHECK(firewall_answer(now, "Any", "60000-60099") == "YES");
}
#endif

TEST_CASE("a silent guessed port is inconclusive; a silent known port is named")
{
	NetworkFacts f = silent(HostOs::Linux);
	f.ip_given = true;
	f.tv_answers = Tri::No;
	auto findings = diagnose_network(f);
	CHECK(find(findings, CheckId::TvAddress)->headline.find("does not prove") != std::string::npos);
	f.tv_port = 7100;
	findings = diagnose_network(f);
	CHECK(find(findings, CheckId::TvAddress)->headline.find("7100") != std::string::npos);
}
