// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "fake_obs.hpp"

#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <nlohmann/json.hpp>

#include <fstream>
#include <map>

struct obs_data {
	nlohmann::json j = nlohmann::json::object();
};
struct obs_data_array {
	std::vector<std::string> keys;
};

namespace {

struct Registered {
	std::string name;
	std::vector<std::string> keys;
};

std::map<obs_hotkey_id, Registered> g_hotkeys;
obs_hotkey_id g_next = 0;
obs_frontend_save_cb g_save = nullptr;
void *g_save_data = nullptr;

Registered *by_name(const std::string &name)
{
	for (auto &kv : g_hotkeys)
		if (kv.second.name == name)
			return &kv.second;
	return nullptr;
}

} // namespace

obs_data_t *obs_data_create()
{
	return new obs_data;
}

obs_data_t *obs_data_create_from_json_file(const char *file)
{
	std::ifstream in(file);
	if (!in)
		return nullptr;
	auto j = nlohmann::json::parse(in, nullptr, false);
	if (!j.is_object())
		return nullptr;
	auto *d = new obs_data;
	d->j = j;
	return d;
}

bool obs_data_save_json_safe(obs_data_t *data, const char *file, const char *, const char *)
{
	std::ofstream out(file);
	out << data->j.dump();
	return static_cast<bool>(out);
}

void obs_data_release(obs_data_t *data)
{
	delete data;
}

void obs_data_set_array(obs_data_t *data, const char *name, obs_data_array_t *array)
{
	data->j[name] = array ? array->keys : std::vector<std::string>();
}

obs_data_array_t *obs_data_get_array(obs_data_t *data, const char *name)
{
	auto it = data->j.find(name);
	if (it == data->j.end())
		return nullptr;
	return new obs_data_array{it->get<std::vector<std::string>>()};
}

void obs_data_array_release(obs_data_array_t *array)
{
	delete array;
}

obs_hotkey_id obs_hotkey_register_frontend(const char *name, const char *, obs_hotkey_func, void *)
{
	g_hotkeys[g_next] = {name, {}};
	return g_next++;
}

void obs_hotkey_unregister(obs_hotkey_id id)
{
	g_hotkeys.erase(id);
}

void obs_hotkey_load(obs_hotkey_id id, obs_data_array_t *data)
{
	auto it = g_hotkeys.find(id);
	if (it != g_hotkeys.end())
		it->second.keys = data->keys;
}

obs_data_array_t *obs_hotkey_save(obs_hotkey_id id)
{
	auto it = g_hotkeys.find(id);
	if (it == g_hotkeys.end())
		return nullptr;
	return new obs_data_array{it->second.keys};
}

void obs_frontend_add_save_callback(obs_frontend_save_cb callback, void *private_data)
{
	g_save = callback;
	g_save_data = private_data;
}

void obs_frontend_remove_save_callback(obs_frontend_save_cb, void *)
{
	g_save = nullptr;
}

void obs_log(int, const char *, ...) {}

namespace fake_obs {

void bind(const std::string &hotkey_name, const std::vector<std::string> &keys)
{
	by_name(hotkey_name)->keys = keys;
}

std::vector<std::string> bound(const std::string &hotkey_name)
{
	Registered *r = by_name(hotkey_name);
	return r ? r->keys : std::vector<std::string>();
}

void save()
{
	if (g_save)
		g_save(nullptr, true, g_save_data);
}

void free_hotkeys()
{
	g_hotkeys.clear();
}

void reset()
{
	g_hotkeys.clear();
	g_save = nullptr;
}

} // namespace fake_obs
