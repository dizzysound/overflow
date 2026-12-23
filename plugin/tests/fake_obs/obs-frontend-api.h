// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#pragma once

#include <obs.h>

typedef void (*obs_frontend_save_cb)(obs_data_t *save_data, bool saving, void *private_data);

void obs_frontend_add_save_callback(obs_frontend_save_cb callback, void *private_data);
void obs_frontend_remove_save_callback(obs_frontend_save_cb callback, void *private_data);
