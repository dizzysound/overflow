// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "remote.hpp"

#include <plugin-support.h>

// obs-websocket-api.h uses assert and strlen without including them.
#include <assert.h>
#include <string.h>

#include <obs-frontend-api.h>
#include <obs-module.h>

#include "third_party/obs-websocket-api.h"

#include <nlohmann/json.hpp>

#include <QMetaObject>

#include <set>

namespace {

constexpr const char *kVendor = "overflow";

void on_frontend_save(obs_data_t *, bool saving, void *p)
{
	if (saving)
		static_cast<RemoteGlue *>(p)->save_bindings();
}

} // namespace

// Gives RemoteControl the controller's rows and switches through the dock backend.
class RemoteGlue::Adapter : public airplay::RemoteBackend {
public:
	explicit Adapter(DockBackend &b) : b_(b) {}
	std::vector<airplay::DisplayRow> rows() const override { return b_.rows(); }
	bool running() const override { return b_.running(); }
	void user_start() override { b_.user_start(); }
	void user_stop() override { b_.user_stop(); }
	void set_display_enabled(const std::string &id, bool on) override { b_.set_display_enabled(id, on); }
	void set_location_enabled(const std::string &loc, bool on) override { b_.set_location_enabled(loc, on); }

private:
	DockBackend &b_;
};

RemoteGlue::RemoteGlue(DockBackend &backend, std::string bindings_file, QObject *parent)
	: QObject(parent),
	  adapter_(new Adapter(backend)),
	  control_(new airplay::RemoteControl(*adapter_)),
	  bindings_file_(std::move(bindings_file))
{
	bindings_ = obs_data_create_from_json_file(bindings_file_.c_str());
	if (!bindings_)
		bindings_ = obs_data_create();

	add_hotkey("blank", "Overflow: blank all", "blank", "");
	add_hotkey("restore", "Overflow: restore", "restore", "");
	add_hotkey("toggle_blank", "Overflow: blank / restore (toggle)", "toggle_blank", "");
	add_hotkey("start", "Overflow: start all", "start", "");
	add_hotkey("stop", "Overflow: stop all", "stop", "");

	obs_frontend_add_save_callback(on_frontend_save, this);
	shared_->glue = this;
	refresh_snapshot();
}

RemoteGlue::~RemoteGlue()
{
	{
		// Vendor callbacks still registered with obs-websocket see no glue from now on.
		std::lock_guard<std::mutex> lock(shared_->m);
		shared_->glue = nullptr;
	}
	obs_frontend_remove_save_callback(
		on_frontend_save,
		this);
	save_bindings();
	for (auto &kv : hotkeys_)
		obs_hotkey_unregister(kv.second->id);
	hotkeys_.clear();
	obs_data_release(bindings_);
}

airplay::RemoteResult RemoteGlue::run(const std::string &type, const std::string &request_json)
{
	airplay::RemoteResult r = control_->handle(type, request_json);
	if (!r.ok)
		obs_log(LOG_WARNING, "remote request %s failed: %s", type.c_str(), r.error.c_str());
	refresh_snapshot();
	return r;
}

void RemoteGlue::refresh_snapshot()
{
	const std::string json = control_->status().json;
	std::lock_guard<std::mutex> lock(shared_->m);
	shared_->snapshot = json;
}

void RemoteGlue::add_hotkey(const std::string &key, const std::string &label, const std::string &type,
			    const std::string &request_json)
{
	if (hotkeys_.count(key))
		return;
	auto owned = std::make_unique<Hotkey>();
	Hotkey &stored = *owned;
	stored.self = this;
	stored.type = type;
	stored.request_json = request_json;
	hotkeys_[key] = std::move(owned);
	stored.id = obs_hotkey_register_frontend(
		("overflow." + key).c_str(), label.c_str(),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			if (!pressed)
				return;
			// OBS calls this on its hotkey thread; run the action on the UI thread.
			auto *hk = static_cast<Hotkey *>(data);
			RemoteGlue *self = hk->self;
			const std::string type = hk->type;
			const std::string json = hk->request_json;
			QMetaObject::invokeMethod(self, [self, type, json] { self->run(type, json); }, Qt::QueuedConnection);
		},
		&stored);
	obs_data_array_t *saved = obs_data_get_array(bindings_, ("overflow." + key).c_str());
	if (saved) {
		obs_hotkey_load(stored.id, saved);
		obs_data_array_release(saved);
	}
}

void RemoteGlue::remove_hotkey(const std::string &key)
{
	auto it = hotkeys_.find(key);
	if (it == hotkeys_.end())
		return;
	obs_hotkey_unregister(it->second->id);
	hotkeys_.erase(it);
}

void RemoteGlue::sync_display_hotkeys()
{
	std::set<std::string> want;
	for (const airplay::DisplayRow &row : adapter_->rows()) {
		if (!row.saved) // a discovered TV gets its hotkeys once it is saved
			continue;
		const std::string name = row.display_name.empty() ? row.device_id : row.display_name;
		const nlohmann::json req = {{"display", row.device_id}};
		for (bool on : {true, false}) {
			const std::string key = std::string(on ? "display_on." : "display_off.") + row.device_id;
			want.insert(key);
			add_hotkey(key, std::string("Overflow: ") + (on ? "turn on " : "turn off ") + name,
				   on ? "display_on" : "display_off", req.dump());
		}
	}
	std::vector<std::string> gone;
	for (const auto &kv : hotkeys_)
		if ((kv.first.rfind("display_", 0) == 0) && !want.count(kv.first))
			gone.push_back(kv.first);
	for (const std::string &key : gone)
		remove_hotkey(key);
	refresh_snapshot();
}

void RemoteGlue::save_bindings()
{
	for (const auto &kv : hotkeys_) {
		obs_data_array_t *arr = obs_hotkey_save(kv.second->id);
		obs_data_set_array(bindings_, ("overflow." + kv.first).c_str(), arr);
		obs_data_array_release(arr);
	}
	obs_data_save_json_safe(bindings_, bindings_file_.c_str(), "tmp", "bak");
}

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
				bool ok = true;
				bool accepted = false;
				{
					// Never wait for the UI thread here: see Shared.
					std::lock_guard<std::mutex> lock(e->shared->m);
					if (!e->shared->glue) {
						ok = false;
					} else {
						body = e->shared->snapshot;
						if (e->type != "status") {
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
				obs_data_set_bool(response, "success", ok);
				if (!ok)
					obs_data_set_string(response, "error", "Overflow is not running");
				if (accepted)
					obs_data_set_bool(response, "accepted", true);
			},
			entry);
	}
	obs_log(LOG_INFO, "obs-websocket vendor \"%s\" registered", kVendor);
}
