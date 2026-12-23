// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/update_check.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <vector>

namespace airplay {

namespace {

bool parse_number(const std::string &s, int *out)
{
	if (s.empty() || s.size() > 6)
		return false;
	if (s.size() > 1 && s[0] == '0')
		return false; // SemVer: no leading zeroes
	int v = 0;
	for (char c : s) {
		if (!std::isdigit(static_cast<unsigned char>(c)))
			return false;
		v = v * 10 + (c - '0');
	}
	*out = v;
	return true;
}

std::vector<std::string> split_dots(const std::string &s)
{
	std::vector<std::string> parts;
	size_t start = 0;
	for (;;) {
		const size_t dot = s.find('.', start);
		parts.push_back(s.substr(start, dot == std::string::npos ? std::string::npos : dot - start));
		if (dot == std::string::npos)
			break;
		start = dot + 1;
	}
	return parts;
}

bool all_digits(const std::string &s)
{
	if (s.empty())
		return false;
	for (char c : s)
		if (!std::isdigit(static_cast<unsigned char>(c)))
			return false;
	return true;
}

int compare_pre(const std::string &a, const std::string &b)
{
	if (a.empty() && b.empty())
		return 0;
	if (a.empty())
		return 1; // a release is above its pre-release
	if (b.empty())
		return -1;
	const std::vector<std::string> pa = split_dots(a), pb = split_dots(b);
	for (size_t i = 0; i < pa.size() && i < pb.size(); ++i) {
		const bool na = all_digits(pa[i]), nb = all_digits(pb[i]);
		int c = 0;
		if (na && nb) {
			// Compare by length, then text: no overflow on long numbers.
			if (pa[i].size() != pb[i].size())
				c = pa[i].size() < pb[i].size() ? -1 : 1;
			else
				c = pa[i].compare(pb[i]);
		} else if (na != nb) {
			c = na ? -1 : 1; // numeric identifiers sort below text ones
		} else {
			c = pa[i].compare(pb[i]);
		}
		if (c != 0)
			return c < 0 ? -1 : 1;
	}
	if (pa.size() == pb.size())
		return 0;
	return pa.size() < pb.size() ? -1 : 1;
}

} // namespace

bool parse_version(const std::string &text, Version *out)
{
	std::string s = text;
	if (!s.empty() && (s[0] == 'v' || s[0] == 'V'))
		s.erase(0, 1);
	const size_t plus = s.find('+');
	if (plus != std::string::npos)
		s.erase(plus);
	std::string pre;
	const size_t dash = s.find('-');
	if (dash != std::string::npos) {
		pre = s.substr(dash + 1);
		s.erase(dash);
		if (pre.empty())
			return false;
		for (const std::string &part : split_dots(pre))
			if (part.empty())
				return false;
	}
	const std::vector<std::string> nums = split_dots(s);
	if (nums.size() != 3)
		return false;
	Version v;
	if (!parse_number(nums[0], &v.major) || !parse_number(nums[1], &v.minor) || !parse_number(nums[2], &v.patch))
		return false;
	v.pre = pre;
	if (out)
		*out = v;
	return true;
}

int compare_versions(const Version &a, const Version &b)
{
	if (a.major != b.major)
		return a.major < b.major ? -1 : 1;
	if (a.minor != b.minor)
		return a.minor < b.minor ? -1 : 1;
	if (a.patch != b.patch)
		return a.patch < b.patch ? -1 : 1;
	return compare_pre(a.pre, b.pre);
}

bool pick_latest_release(const std::string &releases_json, bool include_beta, ReleaseInfo *out)
{
	const nlohmann::json j = nlohmann::json::parse(releases_json, nullptr, false);
	if (j.is_discarded() || !j.is_array())
		return false;
	bool found = false;
	Version best;
	ReleaseInfo best_info;
	for (const nlohmann::json &e : j) {
		if (!e.is_object())
			continue;
		const auto draft = e.find("draft");
		if (draft != e.end() && draft->is_boolean() && draft->get<bool>())
			continue;
		const auto tag = e.find("tag_name");
		if (tag == e.end() || !tag->is_string())
			continue;
		Version v;
		if (!parse_version(tag->get<std::string>(), &v))
			continue;
		const auto pre_it = e.find("prerelease");
		const bool is_pre = (pre_it != e.end() && pre_it->is_boolean() && pre_it->get<bool>()) || !v.pre.empty();
		if (is_pre && !include_beta)
			continue;
		if (found && compare_versions(v, best) <= 0)
			continue;
		ReleaseInfo info;
		info.version = tag->get<std::string>();
		if (!info.version.empty() && (info.version[0] == 'v' || info.version[0] == 'V'))
			info.version.erase(0, 1);
		const auto body = e.find("body");
		if (body != e.end() && body->is_string())
			info.notes = body->get<std::string>();
		const auto url = e.find("html_url");
		if (url != e.end() && url->is_string())
			info.page_url = url->get<std::string>();
		info.prerelease = is_pre;
		best = v;
		best_info = info;
		found = true;
	}
	if (found && out)
		*out = best_info;
	return found;
}

bool is_trusted_release_url(const std::string &url)
{
	static const std::string prefix = "https://github.com/";
	return url.size() > prefix.size() && url.compare(0, prefix.size(), prefix) == 0;
}

bool update_check_due(bool auto_check, int64_t now_unix, int64_t last_check_unix)
{
	if (!auto_check)
		return false;
	if (last_check_unix <= 0 || now_unix < last_check_unix)
		return true;
	return now_unix - last_check_unix >= 24 * 60 * 60;
}

bool update_banner_visible(const Version &current, const ReleaseInfo &release, const std::string &skipped_version,
			   const std::string &later_version)
{
	Version v;
	if (!parse_version(release.version, &v) || compare_versions(v, current) <= 0)
		return false;
	return release.version != skipped_version && release.version != later_version;
}

} // namespace airplay
