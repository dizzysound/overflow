// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The obs-websocket vendor requests. Kept apart from remote.cpp so that the
// hotkey code builds in the tests without obs-websocket.

#include "remote.hpp"

#include <plugin-support.h>

// obs-websocket-api.h uses assert and strlen without including them.
#include <assert.h>
#include <string.h>

#include <obs-module.h>

#include "third_party/obs-websocket-api.h"

#include <QMetaObject>

namespace {

constexpr const char *kVendor = "overflow";

} // namespace

void RemoteGlue::register_vendor()
{
	obs_websocket_vendor vendor = obs_websocket_register_vendor(kVendor);
	if (!vendor) {
		obs_log(LOG_INFO, "obs-websocket not found; the Overflow requests are not available");
		return;
	}
	static const char *const kTypes[] = {"status",     "blank",       "restore",    "toggle_blank", "start",
					     "stop",       "display_on",  "display_off", "location_on",  "location_off"};
	struct Entry {
		std::shared_ptr<Shared> shared;
		std::string type;
	};
	for (const char *type : kTypes) {
		// Lives until OBS exits; obs-websocket keeps the pointer.
		auto *entry = new Entry{shared_, type};
		obs_websocket_vendor_register_request(
			vendor, type,
			[](obs_data_t *request, obs_data_t *response, void *priv) {
				auto *e = static_cast<Entry *>(priv);
				const char *json = request ? obs_data_get_json(request) : "";
				const std::string req = json ? json : "";
				std::string body;
				std::string error;
				bool accepted = false;
				{
					// Never wait for the UI thread here: see Shared.
					std::lock_guard<std::mutex> lock(e->shared->m);
					if (!e->shared->glue) {
						error = "Overflow is not running";
					} else {
						body = e->shared->snapshot;
						error = airplay::request_error(e->type, req, body);
						if (error.empty() && e->type != "status") {
							RemoteGlue *g = e->shared->glue;
							const std::string type = e->type;
							QMetaObject::invokeMethod(
								g, [g, type, req] { g->run(type, req); },
								Qt::QueuedConnection);
							accepted = true;
						}
					}
				}
				obs_data_t *parsed = obs_data_create_from_json(body.c_str());
				if (parsed) {
					obs_data_apply(response, parsed);
					obs_data_release(parsed);
				}
				obs_data_set_bool(response, "success", error.empty());
				if (!error.empty())
					obs_data_set_string(response, "error", error.c_str());
				if (accepted)
					obs_data_set_bool(response, "accepted", true);
			},
			entry);
	}
	obs_log(LOG_INFO, "obs-websocket vendor \"%s\" registered", kVendor);
}
