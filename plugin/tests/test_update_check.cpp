// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/settings.hpp"
#include "airplay/update_check.hpp"

#include <doctest/doctest.h>

using namespace airplay;

namespace {
Version V(const char *s)
{
	Version v;
	REQUIRE(parse_version(s, &v));
	return v;
}
int cmp(const char *a, const char *b) { return compare_versions(V(a), V(b)); }
} // namespace

TEST_CASE("parse_version accepts semver and a leading v, rejects junk")
{
	Version v;
	CHECK(parse_version("v0.3.0", &v));
	CHECK(v.major == 0);
	CHECK(v.minor == 3);
	CHECK(v.patch == 0);
	CHECK(v.pre.empty());
	CHECK(parse_version("1.2.3-beta.1+build5", &v));
	CHECK(v.pre == "beta.1");
	for (const char *bad : {"", "1.2", "1.2.3.4", "a.b.c", "1.2.x", "1.2.3-", "1.2.3-a..b", "-1.2.3", "1.-2.3", "0.09.0", "01.2.3", "1.2.03"})
		CHECK_FALSE(parse_version(bad, &v));
}

TEST_CASE("compare_versions follows semver precedence")
{
	CHECK(cmp("0.3.0", "0.3.0") == 0);
	CHECK(cmp("0.3.1", "0.3.0") > 0);
	CHECK(cmp("0.10.0", "0.9.9") > 0); // numeric, not text
	CHECK(cmp("1.0.0", "0.99.99") > 0);
	CHECK(cmp("1.0.0-beta.1", "1.0.0") < 0);
	CHECK(cmp("1.0.0-beta.2", "1.0.0-beta.10") < 0);
	CHECK(cmp("1.0.0-alpha", "1.0.0-beta") < 0);
	CHECK(cmp("1.0.0-beta", "1.0.0-beta.1") < 0);
	CHECK(cmp("1.0.0-1", "1.0.0-alpha") < 0);
	CHECK(cmp("1.0.0+a", "1.0.0+b") == 0);
}

namespace {
const char *kReleases = R"([
 {"tag_name":"v0.4.0-beta.1","draft":false,"prerelease":true,"body":"beta notes","html_url":"https://github.com/dizzysound/overflow/releases/tag/v0.4.0-beta.1"},
 {"tag_name":"v0.9.0","draft":true,"prerelease":false,"body":"draft","html_url":"https://github.com/x/y"},
 {"tag_name":"v0.3.0","draft":false,"prerelease":false,"body":"What is new","html_url":"https://github.com/dizzysound/overflow/releases/tag/v0.3.0"},
 {"tag_name":"v0.2.1","draft":false,"prerelease":false,"body":"old","html_url":"https://github.com/dizzysound/overflow/releases/tag/v0.2.1"},
 {"tag_name":"nightly","draft":false,"prerelease":false}
])";
}

TEST_CASE("pick_latest_release ignores drafts, bad tags and (by default) pre-releases")
{
	ReleaseInfo r;
	REQUIRE(pick_latest_release(kReleases, false, &r));
	CHECK(r.version == "0.3.0");
	CHECK(r.notes == "What is new");
	CHECK(r.page_url == "https://github.com/dizzysound/overflow/releases/tag/v0.3.0");
	CHECK_FALSE(r.prerelease);
}

TEST_CASE("pick_latest_release includes pre-releases when asked, still not drafts")
{
	ReleaseInfo r;
	REQUIRE(pick_latest_release(kReleases, true, &r));
	CHECK(r.version == "0.4.0-beta.1");
	CHECK(r.prerelease);
}

TEST_CASE("pick_latest_release fails quietly on unusable input")
{
	ReleaseInfo r;
	CHECK_FALSE(pick_latest_release("", false, &r));
	CHECK_FALSE(pick_latest_release("not json", false, &r));
	CHECK_FALSE(pick_latest_release("{\"message\":\"rate limited\"}", false, &r));
	CHECK_FALSE(pick_latest_release("[]", false, &r));
	CHECK_FALSE(pick_latest_release("[1,null,\"x\",{}]", false, &r));
}

TEST_CASE("is_trusted_release_url allows only github.com over https")
{
	CHECK(is_trusted_release_url("https://github.com/dizzysound/overflow/releases/tag/v0.3.0"));
	CHECK_FALSE(is_trusted_release_url("http://github.com/x"));
	CHECK_FALSE(is_trusted_release_url("https://github.com.evil.example/x"));
	CHECK_FALSE(is_trusted_release_url("file:///etc/passwd"));
	CHECK_FALSE(is_trusted_release_url(""));
}

TEST_CASE("update_check_due: at most once a day, never when off")
{
	const int64_t day = 24 * 60 * 60;
	CHECK(update_check_due(true, 1000000, 0));
	CHECK(update_check_due(true, 1000000 + day, 1000000));
	CHECK_FALSE(update_check_due(true, 1000000 + day - 1, 1000000));
	CHECK(update_check_due(true, 500, 1000000)); // clock went back
	CHECK_FALSE(update_check_due(false, 1000000 + 10 * day, 0));
}

TEST_CASE("banner shows only for a newer, not skipped, not postponed release")
{
	ReleaseInfo r;
	r.version = "0.4.0";
	const Version cur = V("0.3.0");
	CHECK(update_banner_visible(cur, r, "", ""));
	CHECK_FALSE(update_banner_visible(V("0.4.0"), r, "", "")); // up to date
	CHECK_FALSE(update_banner_visible(V("0.5.0"), r, "", "")); // newer than the release
	CHECK_FALSE(update_banner_visible(cur, r, "0.4.0", ""));   // skipped
	CHECK_FALSE(update_banner_visible(cur, r, "", "0.4.0"));   // Later
	CHECK(update_banner_visible(cur, r, "0.3.5", "0.3.5"));    // an older skip does not hide a newer release
	r.version = "0.4.1";
	CHECK(update_banner_visible(cur, r, "0.4.0", "0.4.0"));
	r.version = "garbage";
	CHECK_FALSE(update_banner_visible(cur, r, "", ""));
	r.version = "0.4.0-beta.1";
	CHECK(update_banner_visible(cur, r, "", ""));
	CHECK_FALSE(update_banner_visible(V("0.4.0"), r, "", "")); // a beta of what you run
}

TEST_CASE("update settings default on/off and survive a save and load")
{
	Settings s;
	CHECK(s.global.check_updates);
	CHECK_FALSE(s.global.include_beta);
	CHECK(s.global.skipped_update_version.empty());
	CHECK(s.global.last_update_check == 0);
	s.global.check_updates = false;
	s.global.include_beta = true;
	s.global.skipped_update_version = "0.4.0";
	s.global.last_update_check = 1766000000;
	std::string warning;
	const Settings t = settings_from_json(settings_to_json(s), &warning);
	CHECK(t.global == s.global);
	const Settings d = settings_from_json("{\"version\":1,\"global\":{}}", &warning);
	CHECK(d.global.check_updates);
	CHECK(d.global.last_update_check == 0);
}
