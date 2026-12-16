// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "airplay/redact.hpp"

#include <array>
#include <cctype>
#include <string_view>

namespace airplay {

namespace {

bool is_token_char(char c)
{
	return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '+' || c == '/' || c == '=' || c == '-' ||
	       c == '_';
}

bool is_hex_char(char c)
{
	return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

bool iequals(std::string_view a, std::string_view b)
{
	if (a.size() != b.size())
		return false;
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
			return false;
	}
	return true;
}

bool is_secret_json_key(std::string_view key)
{
	constexpr std::array<std::string_view, 7> kSecretKeys{
		"value", "password", "pin", "ed25519_seed", "password_protected", "secret", "token",
	};
	for (std::string_view k : kSecretKeys) {
		if (iequals(key, k))
			return true;
	}
	return false;
}

bool match_authorization_header(std::string_view line, size_t pos, size_t &after_colon)
{
	constexpr std::string_view kAuth = "authorization:";
	if (pos > 0 && is_token_char(line[pos - 1]))
		return false;
	if (pos + kAuth.size() > line.size())
		return false;
	if (!iequals(line.substr(pos, kAuth.size()), kAuth))
		return false;
	after_colon = pos + kAuth.size();
	return true;
}

bool match_secret_json_field(std::string_view line, size_t pos, size_t &value_start, size_t &value_end)
{
	if (line[pos] != '"')
		return false;
	const size_t key_start = pos + 1;
	size_t key_end = key_start;
	while (key_end < line.size() && line[key_end] != '"' && line[key_end] != '\\' && line[key_end] != '\r' &&
	       line[key_end] != '\n') {
		++key_end;
	}
	if (key_end >= line.size() || line[key_end] != '"')
		return false;
	if (!is_secret_json_key(line.substr(key_start, key_end - key_start)))
		return false;

	size_t p = key_end + 1;
	while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
		++p;
	if (p >= line.size() || line[p] != ':')
		return false;
	++p;
	while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
		++p;
	if (p >= line.size() || line[p] != '"')
		return false;

	value_start = p + 1;
	size_t q = value_start;
	while (q < line.size() && line[q] != '\r' && line[q] != '\n') {
		if (line[q] == '\\' && q + 1 < line.size()) {
			q += 2;
			continue;
		}
		if (line[q] == '"') {
			value_end = q;
			return true;
		}
		++q;
	}
	return false;
}

} // namespace

std::string redact_secrets(const std::string &line)
{
	std::string out;
	out.reserve(line.size());

	size_t i = 0;
	while (i < line.size()) {
		size_t after_colon = 0;
		if (match_authorization_header(line, i, after_colon)) {
			out.append(line, i, after_colon - i);
			out += " <redacted>";
			i = after_colon;
			while (i < line.size() && line[i] != '\r' && line[i] != '\n')
				++i;
			continue;
		}

		size_t val_start = 0;
		size_t val_end = 0;
		if (match_secret_json_field(line, i, val_start, val_end)) {
			out.append(line, i, val_start - i);
			out += "<redacted>\"";
			i = val_end + 1;
			continue;
		}

		if (!is_token_char(line[i])) {
			out += line[i];
			++i;
			continue;
		}

		size_t j = i;
		bool all_hex = true;
		bool has_url_safe = false;
		bool has_digit = false;
		bool has_upper = false;
		bool has_lower = false;
		while (j < line.size() && is_token_char(line[j])) {
			const unsigned char ch = static_cast<unsigned char>(line[j]);
			if (all_hex && !is_hex_char(line[j]))
				all_hex = false;
			if (line[j] == '-' || line[j] == '_')
				has_url_safe = true;
			if (std::isdigit(ch) != 0)
				has_digit = true;
			else if (std::isupper(ch) != 0)
				has_upper = true;
			else if (std::islower(ch) != 0)
				has_lower = true;
			++j;
		}
		const size_t run_len = j - i;

		// Redact 32+ char hex keys, 40+ char standard base64 tokens, or 40+ char
		// URL-safe base64 tokens that contain digits or mixed case (leaving long
		// lowercase snake_case/kebab-case identifiers untouched).
		const bool is_secret_run = (all_hex && run_len >= 32) ||
					   (!has_url_safe && run_len >= 40) ||
					   (has_url_safe && run_len >= 40 && (has_digit || (has_upper && has_lower)));
		if (is_secret_run)
			out += "<redacted>";
		else
			out.append(line, i, run_len);

		i = j;
	}

	return out;
}

} // namespace airplay
