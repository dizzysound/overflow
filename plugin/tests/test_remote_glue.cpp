// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "remote.hpp"

#include "fake_obs.hpp"

#include <doctest/doctest.h>

#include <QTemporaryDir>

namespace {

using Keys = std::vector<std::string>;

// Stands in for the controller's change signal.
class Source : public QObject {
	Q_OBJECT

signals:
	void rows_changed();
};

// The dock backend with one saved display; RemoteGlue only reads rows().
struct Backend : DockBackend {
	airplay::Settings settings_;
	std::string name = "Lobby";

	std::vector<airplay::DisplayRow> rows() const override
	{
		airplay::DisplayRow r;
		r.device_id = "AA:01";
		r.display_name = name;
		r.saved = true;
		return {r};
	}
	std::vector<airplay::DisplayGroup> groups() const override { return {}; }
	std::vector<std::string> locations() const override { return {}; }
	const airplay::Settings &settings() const override { return settings_; }
	bool running() const override { return false; }
	std::string status_text() const override { return {}; }
	std::string count_text() const override { return {}; }
	std::string drop_banner() const override { return {}; }
	bool drop_banner_is_notice() const override { return false; }
	std::vector<std::string> available_encoders() const override { return {}; }
	std::vector<std::string> scene_names() const override { return {}; }
	bool can_remember_passwords() const override { return false; }
	std::string diagnostics_report() const override { return {}; }
	std::string plugin_version() const override { return {}; }
	void set_display_enabled(const std::string &, bool) override {}
	void set_location_enabled(const std::string &, bool) override {}
	void rename_display(const std::string &, const std::string &) override {}
	void update_display(const airplay::DisplaySettings &) override {}
	void update_global(const airplay::GlobalSettings &) override {}
	void add_display(const std::string &, const std::string &, int, const std::string &) override {}
	void user_start() override {}
	void user_stop() override {}
	void restart_display(const std::string &) override {}
	void reconnect_display(const std::string &) override {}
	void forget_display(const std::string &) override {}
	void remove_display(const std::string &) override {}
	void forget_password(const std::string &) override {}
	bool start_sync_test(const std::string &) override { return false; }
	void stop_sync_test(const std::string &) override {}
	airplay::SyncTestStatus sync_test_status(const std::string &) const override { return {}; }
	std::string sync_test_delay_text(const std::string &) const override { return {}; }
	void answer_credential(const std::string &, const std::string &, bool) override {}
};

// One OBS run: the plugin loads, then OBS quits in its own order (save while
// the hotkeys exist, free the hotkeys, unload the plugin).
template<typename F> void session(const std::string &file, F use)
{
	fake_obs::reset();
	Backend backend;
	RemoteGlue glue(backend, file);
	glue.sync_display_hotkeys();
	use();
	fake_obs::save();
	fake_obs::free_hotkeys();
}

} // namespace

TEST_CASE("hotkey bindings survive OBS restarts, and a cleared key stays cleared")
{
	QTemporaryDir dir;
	const std::string file = dir.filePath("hotkeys.json").toStdString();

	session(file, [] {
		fake_obs::bind("overflow.blank", {"ctrl+F13"});
		fake_obs::bind("overflow.display_on.AA:01", {"ctrl+F17"});
	});
	for (int restart = 0; restart < 2; restart++)
		session(file, [] {
			CHECK(fake_obs::bound("overflow.blank") == Keys{"ctrl+F13"});
			CHECK(fake_obs::bound("overflow.display_on.AA:01") == Keys{"ctrl+F17"});
		});

	session(file, [] { fake_obs::bind("overflow.blank", {}); });
	session(file, [] {
		CHECK(fake_obs::bound("overflow.blank").empty());
		CHECK(fake_obs::bound("overflow.display_on.AA:01") == Keys{"ctrl+F17"});
	});
}

TEST_CASE("a save after OBS freed the hotkeys keeps the saved bindings")
{
	QTemporaryDir dir;
	const std::string file = dir.filePath("hotkeys.json").toStdString();

	session(file, [] { fake_obs::bind("overflow.blank", {"ctrl+F13"}); });
	fake_obs::reset();
	{
		Backend backend;
		RemoteGlue glue(backend, file);
		fake_obs::free_hotkeys();
		glue.save_bindings();
	}
	session(file, [] { CHECK(fake_obs::bound("overflow.blank") == Keys{"ctrl+F13"}); });
}

TEST_CASE("a renamed display is accepted by its new name as soon as the change is signalled")
{
	QTemporaryDir dir;
	fake_obs::reset();
	Backend backend;
	Source source;
	RemoteGlue glue(backend, dir.filePath("hotkeys.json").toStdString());
	glue.follow(&source);

	backend.name = "Foyer";
	emit source.rows_changed(); // no event loop turn: a websocket request can arrive now

	CHECK(airplay::request_error("display_off", R"({"display":"Foyer"})", glue.snapshot()) == "");
}

#include "test_remote_glue.moc"
