// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#pragma once

#include <QDialog>
#include <QString>

#include <functional>
#include <memory>
#include <mutex>
#include <string>

class QLabel;
class QLineEdit;
class QPushButton;

// "Can't see my TV?": runs read-only network checks and lists the likely
// causes in plain words, each with a one-line fix.
class CantSeeTvDialog : public QDialog {
public:
	// `displays_found` is how many displays the dock lists now. `add_by_ip` opens
	// the dock's "Add display..." dialog. `helper_path` is the running helper.
	// `port_for` gives the known AirPlay port at an address, or 0.
	CantSeeTvDialog(int displays_found, std::function<void()> add_by_ip, std::string helper_path = {},
			QWidget *parent = nullptr, std::function<int(const std::string &)> port_for = {});
	~CantSeeTvDialog() override;

	QLabel *results() const { return results_; }
	QPushButton *check_button() const { return check_; }
	void show_results(const QString &html); // GUI thread only

private:
	void run_check();

	int displays_found_;
	std::string helper_path_;
	std::function<int(const std::string &)> port_for_;
	QLineEdit *ip_ = nullptr;
	QPushButton *check_ = nullptr;
	QLabel *results_ = nullptr;
	// The worker thread outlives the dialog if the user closes it mid-check; it
	// only posts its result while `alive` holds the dialog.
	struct Relay {
		std::mutex lock;
		CantSeeTvDialog *dialog = nullptr;
	};
	std::shared_ptr<Relay> relay_ = std::make_shared<Relay>();
	bool running_ = false;
};
