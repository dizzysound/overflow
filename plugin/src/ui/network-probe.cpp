// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "network-probe.hpp"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QUdpSocket>

#include <memory>
#include <vector>

using airplay::Tri;

namespace {

// Runs a read-only command. Returns false if it is missing, fails, or is too slow.
bool run(const QString &program, const QStringList &args, int timeout_ms, QString &out)
{
	QProcess p;
	p.start(program, args);
	if (!p.waitForStarted(2000))
		return false;
	if (!p.waitForFinished(timeout_ms)) {
		p.kill();
		p.waitForFinished(1000);
		return false;
	}
	if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
		return false;
	out = QString::fromLocal8Bit(p.readAllStandardOutput());
	return true;
}

// DNS query: PTR _airplay._tcp.local, class IN with the unicast-response bit,
// so TVs answer to our own port and we need not bind the shared mDNS port.
QByteArray airplay_query()
{
	QByteArray q;
	q.append(char(0)).append(char(0)); // id
	q.append(char(0)).append(char(0)); // flags: query
	q.append(char(0)).append(char(1)); // 1 question
	q.append(char(0)).append(char(0)); // answers
	q.append(char(0)).append(char(0)); // authority
	q.append(char(0)).append(char(0)); // additional
	for (const char *label : {"_airplay", "_tcp", "local"}) {
		const QByteArray l(label);
		q.append(char(l.size()));
		q.append(l);
	}
	q.append(char(0));
	q.append(char(0)).append(char(12)); // PTR
	q.append(char(0x80)).append(char(1)); // IN, unicast-response
	return q;
}

QString plain_address(QHostAddress a)
{
	a.setScopeId(QString());
	return a.toString();
}

QSet<QString> local_addresses()
{
	QSet<QString> out;
	for (const QHostAddress &a : QNetworkInterface::allAddresses())
		out.insert(plain_address(a));
	return out;
}

bool can_multicast(const QNetworkInterface &i)
{
	const auto f = i.flags();
	return (f & QNetworkInterface::IsUp) && (f & QNetworkInterface::IsRunning) &&
	       (f & QNetworkInterface::CanMulticast) && !(f & QNetworkInterface::IsLoopBack);
}

// How many other hosts answered, or -1 if no query could be sent. The receiver
// helper browses every eligible interface over IPv4 and IPv6, so the probe asks
// on each of them too; a reply on any one counts.
int count_mdns_replies()
{
	const QByteArray query = airplay_query();
	std::vector<std::unique_ptr<QUdpSocket>> sockets;
	bool skipped = false; // a link with that address family could not be queried
	for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
		if (!can_multicast(i))
			continue;
		for (const bool v6 : {false, true}) {
			bool has_family = false;
			for (const QNetworkAddressEntry &e : i.addressEntries())
				if (e.ip().protocol() == (v6 ? QAbstractSocket::IPv6Protocol : QAbstractSocket::IPv4Protocol))
					has_family = true;
			if (!has_family)
				continue;
			auto s = std::make_unique<QUdpSocket>();
			if (!s->bind(v6 ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4, 0)) {
				skipped = true;
				continue;
			}
			s->setMulticastInterface(i);
			const QHostAddress group(v6 ? QStringLiteral("ff02::fb") : QStringLiteral("224.0.0.251"));
			if (s->writeDatagram(query, group, 5353) < 0) {
				skipped = true;
				continue;
			}
			sockets.push_back(std::move(s));
		}
	}
	if (sockets.empty())
		return -1;
	const QSet<QString> mine = local_addresses();
	QSet<QString> seen;
	QElapsedTimer clock;
	clock.start();
	while (clock.elapsed() < 2500) {
		for (auto &socket : sockets) {
			// The first wait lets the time pass; the others only drain what is there.
			socket->waitForReadyRead(sockets.size() > 1 ? 10 : 200);
			while (socket->hasPendingDatagrams()) {
				QHostAddress from;
				QByteArray buf(static_cast<int>(socket->pendingDatagramSize()), 0);
				socket->readDatagram(buf.data(), buf.size(), &from);
				const QString text = plain_address(from);
				if (!mine.contains(text))
					seen.insert(text);
			}
		}
	}
	// Silence on a partial search proves nothing: report "could not search".
	if (seen.isEmpty() && skipped)
		return -1;
	return static_cast<int>(seen.size());
}

bool looks_like_vpn(const QNetworkInterface &i)
{
	const QString name = i.name().toLower();
	const QString label = i.humanReadableName().toLower();
	for (const char *prefix : {"tun", "tap", "wg", "ppp", "ipsec", "utun", "tailscale", "zt"})
		if (name.startsWith(QLatin1String(prefix)))
			return true;
	for (const char *word : {"vpn", "wireguard", "tap-windows", "openvpn", "anyconnect", "tailscale", "zerotier"})
		if (label.contains(QLatin1String(word)))
			return true;
	return false;
}

struct Interfaces {
	std::vector<airplay::Ipv4Net> nets; // real (non-VPN) networks
	Tri vpn = Tri::No;
	Tri wifi = Tri::Unknown;
};

Interfaces read_interfaces()
{
	Interfaces out;
	bool any_wifi = false, any_wired = false;
	for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
		const auto flags = i.flags();
		if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
		    (flags & QNetworkInterface::IsLoopBack))
			continue;
		bool has_v4 = false;
		for (const QNetworkAddressEntry &e : i.addressEntries()) {
			if (e.ip().protocol() != QAbstractSocket::IPv4Protocol)
				continue;
			has_v4 = true;
			if (!looks_like_vpn(i))
				out.nets.push_back({e.ip().toIPv4Address(), e.prefixLength()});
		}
		if (!has_v4)
			continue; // macOS keeps IPv6-only utun links for system use; not a VPN
		if (looks_like_vpn(i)) {
			out.vpn = Tri::Yes;
			continue;
		}
		if (i.type() == QNetworkInterface::Wifi)
			any_wifi = true;
		else if (i.type() == QNetworkInterface::Ethernet)
			any_wired = true;
	}
	out.wifi = any_wifi ? Tri::Yes : (any_wired ? Tri::No : Tri::Unknown);
	return out;
}

#ifdef _WIN32
Tri windows_ps(const QString &script)
{
	QString out;
	if (!run(QStringLiteral("powershell.exe"),
		 {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-Command"), script},
		 20000, out))
		return Tri::Unknown;
	const QString word = out.trimmed();
	if (word == QLatin1String("YES"))
		return Tri::Yes;
	if (word == QLatin1String("NO"))
		return Tri::No;
	return Tri::Unknown;
}

// PowerShell that sets $cats to the network categories ('Public', 'Private',
// 'DomainAuthenticated') of the connections that carry the TV's traffic: the
// connection that routes to the TV when its address is given, else every
// connected network. $cats is empty when that cannot be told.
QString windows_categories(const std::string &ip)
{
	QString s = QStringLiteral("$cats = @(); ");
	if (!ip.empty()) // the address passed parse_ipv4: four numbers and dots
		s += QStringLiteral(
			"$idx = (Find-NetRoute -RemoteIPAddress '%1' | Where-Object { $_.InterfaceIndex } | Select-Object -First 1).InterfaceIndex; "
			"if ($idx) { $cats = @(Get-NetConnectionProfile -InterfaceIndex $idx | ForEach-Object { [string]$_.NetworkCategory }) } ")
			     .arg(QString::fromStdString(ip));
	else
		s += QStringLiteral(
			"$cats = @(Get-NetConnectionProfile | Where-Object { $_.IPv4Connectivity -ne 'Disconnected' } | "
			"ForEach-Object { [string]$_.NetworkCategory }) ");
	return s + QStringLiteral("; ");
}

// Private or Domain: Yes. Every TV-facing network Public: No. Mixed or unknown: Unknown.
Tri windows_network_private(const std::string &ip)
{
	return windows_ps(windows_categories(ip) +
			  QStringLiteral("try { if ($cats.Count -eq 0) { 'UNKNOWN' } "
					 "elseif (@($cats | Where-Object { $_ -ne 'Public' }).Count -eq 0) { 'NO' } "
					 "elseif (@($cats | Where-Object { $_ -eq 'Public' }).Count -eq 0) { 'YES' } else { 'UNKNOWN' } } "
					 "catch { 'UNKNOWN' }"));
}

// Yes: every TV-facing network has its firewall off, or an enabled inbound allow
// rule for UDP 60000-60099 or for overflow-helper.exe that covers its category.
// No: the firewall is on and no such rule exists at all. Unknown: anything
// else, for example a rule that covers only some of the networks.
Tri windows_firewall_allows(const std::string &ip)
{
	return windows_ps(windows_categories(ip) +
			  QStringLiteral(
				  "try { if ($cats.Count -eq 0) { 'UNKNOWN'; exit }; "
				  "$on = @(Get-NetFirewallProfile -PolicyStore ActiveStore | Where-Object { $_.Enabled -eq 'True' } | ForEach-Object { [string]$_.Name }); "
				  "$map = @{ 'Public'='Public'; 'Private'='Private'; 'DomainAuthenticated'='Domain' }; "
				  "$need = @($cats | ForEach-Object { $map[$_] } | Where-Object { $_ -and ($on -contains $_) }); "
				  "if ($need.Count -eq 0) { 'YES'; exit }; "
				  "$hit = @(); $scoped = $false; "
				  "foreach ($x in (Get-NetFirewallRule -PolicyStore ActiveStore -Direction Inbound -Enabled True)) { "
				  "$p = $x | Get-NetFirewallPortFilter; "
				  "$app = [string](($x | Get-NetFirewallApplicationFilter).Program); "
				  "$udp = ($p.Protocol -eq 'UDP' -or $p.Protocol -eq 'Any'); "
				  "$ports = ($p.LocalPort -join ','); "
				  "$portHit = $udp -and ($ports -match '60000-60099'); "
				  "$anyPort = $udp -and ($ports -eq 'Any'); "
				  "$appHit = ($app -match 'overflow-helper') -and $anyPort; "
				  "$appAny = ($app -eq 'Any' -or $app -eq ''); "
				  "$relevant = $portHit -or $appHit -or ($anyPort -and $appAny); "
				  "if (-not $relevant) { continue }; "
				  "if ($x.Action -ne 'Allow') { 'UNKNOWN'; exit }; "
				  "if (-not ($portHit -or $appHit)) { continue }; "
				  "$remote = [string](($x | Get-NetFirewallAddressFilter).RemoteAddress); "
				  "if ($remote -ne 'Any') { $scoped = $true; continue }; "
				  "if ($portHit -and -not $appAny -and $app -notmatch 'overflow-helper') { $scoped = $true; continue }; "
				  "$hit += $x }; "
				  "if ($hit.Count -eq 0) { if ($scoped) { 'UNKNOWN' } else { 'NO' }; exit }; "
				  "foreach ($n in $need) { $ok = $false; foreach ($x in $hit) { "
				  "$pr = [string]$x.Profile; if ($pr -match 'Any' -or $pr -match $n) { $ok = $true } }; "
				  "if (-not $ok) { 'UNKNOWN'; exit } }; "
				  "'YES' } "
				  "catch { 'UNKNOWN' }"));
}
#endif

#ifdef __linux__
// Yes: every active firewalld zone allows the port (listed, or target ACCEPT).
// No: no active zone does and none has a service that could open it. Unknown
// otherwise, for example when the zones differ (which one faces the TV is not
// read) or a zone has services whose ports are not listed here.
Tri linux_firewall_allows()
{
	QString out;
	const QString fwcmd = QStandardPaths::findExecutable(QStringLiteral("firewall-cmd"));
	if (fwcmd.isEmpty() || !run(fwcmd, {QStringLiteral("--state")}, 3000, out) || out.trimmed() != QLatin1String("running"))
		return Tri::Unknown; // ufw and nftables rules need root to read
	if (!run(fwcmd, {QStringLiteral("--get-active-zones")}, 3000, out))
		return Tri::Unknown;
	QStringList zones;
	for (const QString &line : out.split(QLatin1Char('\n')))
		if (!line.isEmpty() && !line.at(0).isSpace())
			zones << line.trimmed();
	if (zones.isEmpty())
		return Tri::Unknown;
	static const QSet<QString> plain_services = {QStringLiteral("ssh"), QStringLiteral("dhcpv6-client"),
						     QStringLiteral("mdns"), QStringLiteral("samba-client"),
						     QStringLiteral("cockpit")};
	int allowing = 0;
	bool unclear = false;
	for (const QString &zone : zones) {
		QString info;
		if (!run(fwcmd, {QStringLiteral("--zone=") + zone, QStringLiteral("--list-all")}, 3000, info))
			return Tri::Unknown;
		bool allows = false;
		bool rich = false;
		for (const QString &line : info.split(QLatin1Char('\n'))) {
			const QString l = line.trimmed();
			if (l.startsWith(QLatin1String("ports:")) && l.mid(6).contains(QLatin1String("60000-60099/udp")))
				allows = true;
			// A rich rule can drop or accept before the listed ports apply.
			if (l.startsWith(QLatin1String("rich rules:")) && !l.mid(11).trimmed().isEmpty())
				rich = true;
			if (rich == false && l.startsWith(QLatin1String("rule ")))
				rich = true;
			if (l.startsWith(QLatin1String("target:")) && l.contains(QLatin1String("ACCEPT")))
				allows = true;
			if (l.startsWith(QLatin1String("services:")))
				for (const QString &svc : l.mid(9).split(QLatin1Char(' '), Qt::SkipEmptyParts))
					if (!plain_services.contains(svc))
						unclear = true;
		}
		if (rich)
			return Tri::Unknown;
		allowing += allows ? 1 : 0;
	}
	if (allowing == static_cast<int>(zones.size()))
		return Tri::Yes;
	if (allowing == 0 && !unclear)
		return Tri::No;
	return Tri::Unknown;
}
#endif

} // namespace

airplay::NetworkFacts probe_network(const std::string &ip, int displays_found)
{
	airplay::NetworkFacts f;
#if defined(_WIN32)
	f.os = airplay::HostOs::Windows;
#elif defined(__APPLE__)
	f.os = airplay::HostOs::MacOS;
#else
	f.os = airplay::HostOs::Linux;
#endif
	f.displays_found = displays_found;

	const Interfaces ifs = read_interfaces();
	f.vpn_active = ifs.vpn;
	f.on_wifi = ifs.wifi;

	uint32_t tv = 0;
	if (!ip.empty() && airplay::parse_ipv4(ip, tv)) {
		f.ip_given = true;
		f.same_subnet = airplay::in_same_subnet(tv, ifs.nets);
	}

	f.mdns_replies = count_mdns_replies();

#if defined(_WIN32)
	f.network_private = windows_network_private(ip);
	f.firewall_allows_receivers = windows_firewall_allows(ip);
#elif defined(__linux__)
	f.firewall_allows_receivers = linux_firewall_allows();
#endif
	return f;
}
