// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

// The "Overflow X.Y.Z is available" banner at the top of the dock, and the
// update check behind it. Notify only: it never downloads or installs
// anything, and it never opens a dialog (the dock is the only place it shows,
// so nothing can pop up over a live show). The one request it makes is a
// plain HTTPS GET of the public releases list on GitHub, made by
// `overflow-helper -list-releases`.
#pragma once

#include "airplay/update_check.hpp"
#include "dock-backend.hpp"

#include <QFrame>
#include <QString>

#include <functional>
#include <optional>
#include <string>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;

class UpdateBanner : public QFrame {
public:
	// ok = false: no usable reply (offline, HTTP error, timeout); body is then
	// the reason, or empty.
	using Reply = std::function<void(bool ok, std::string body)>;
	using Fetcher = std::function<void(Reply)>;

	explicit UpdateBanner(DockBackend *backend, QWidget *parent = nullptr);

	// Checks once shortly after OBS starts (when "Check for updates
	// automatically" is on), then re-checks about hourly and runs the check
	// only when a day has passed since the last one.
	void start_auto_checks();
	// The Check now button. done gets a one-line result for the settings dialog.
	// include_beta is the dialog's checkbox, which is not saved yet: it changes
	// only the result line. The dock notice always follows the saved settings.
	void check_now(std::function<void(QString)> done, std::optional<bool> include_beta = {});
	// Re-applies the saved settings to the last reply.
	void refresh();
	// What the hourly timer does; public so tests can call it.
	void auto_check_tick();

	// Test seam: replaces the helper run.
	void set_fetcher(Fetcher fetcher) { fetcher_ = std::move(fetcher); }

	QLabel *title_label() const { return title_; }
	QPushButton *whats_new_button() const { return whats_new_; }
	QPushButton *download_button() const { return download_; }
	QPushButton *skip_button() const { return skip_; }
	QPushButton *later_button() const { return later_; }
	QPlainTextEdit *notes_view() const { return notes_; }
	const airplay::ReleaseInfo &release() const { return release_; }

private:
	void run_check(std::function<void(QString)> done, bool manual, std::optional<bool> include_beta = {});
	void on_reply(bool ok, const std::string &body, bool manual, std::optional<bool> include_beta,
		      const std::function<void(QString)> &done);
	void select_release();
	void update_visibility();
	void fetch(Reply reply);

	DockBackend *backend_;
	Fetcher fetcher_;
	QTimer *timer_ = nullptr;
	QLabel *title_ = nullptr;
	QPushButton *whats_new_ = nullptr;
	QPushButton *download_ = nullptr;
	QPushButton *skip_ = nullptr;
	QPushButton *later_ = nullptr;
	QPlainTextEdit *notes_ = nullptr;
	std::string releases_; // the last usable reply
	airplay::ReleaseInfo release_;
	bool have_release_ = false;
	bool checking_ = false;
	std::string later_version_; // "Later": hidden until OBS restarts
};
