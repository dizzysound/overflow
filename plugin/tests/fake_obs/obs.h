// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The part of libobs that src/remote.cpp uses, for tests. A "binding" is a
// string. As in OBS, obs_hotkey_save returns null once the hotkeys are freed,
// which OBS does at shutdown before it unloads the plugins.
#pragma once

#include <cstddef>

struct obs_data;
struct obs_data_array;
struct obs_hotkey;
typedef struct obs_data obs_data_t;
typedef struct obs_data_array obs_data_array_t;
typedef struct obs_hotkey obs_hotkey_t;
typedef std::size_t obs_hotkey_id;
typedef void (*obs_hotkey_func)(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);

#define OBS_INVALID_HOTKEY_ID (~(obs_hotkey_id)0)

enum { LOG_ERROR = 100, LOG_WARNING = 200, LOG_INFO = 300 };

obs_data_t *obs_data_create();
obs_data_t *obs_data_create_from_json_file(const char *file);
bool obs_data_save_json_safe(obs_data_t *data, const char *file, const char *temp_ext, const char *backup_ext);
void obs_data_release(obs_data_t *data);
void obs_data_set_array(obs_data_t *data, const char *name, obs_data_array_t *array);
obs_data_array_t *obs_data_get_array(obs_data_t *data, const char *name);
void obs_data_array_release(obs_data_array_t *array);

obs_hotkey_id obs_hotkey_register_frontend(const char *name, const char *description, obs_hotkey_func func, void *data);
void obs_hotkey_unregister(obs_hotkey_id id);
void obs_hotkey_load(obs_hotkey_id id, obs_data_array_t *data);
obs_data_array_t *obs_hotkey_save(obs_hotkey_id id);
