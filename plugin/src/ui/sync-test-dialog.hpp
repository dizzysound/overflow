// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#pragma once

#include <QDialog>

#include <string>

class QLabel;
class QPushButton;
class QTimer;
class DockBackend;

// "Test this TV": starts and stops one display's sync test, and shows the TV
// delay in use. The test is off until Start test is pressed, ends by itself,
// and ends when this dialog closes.
class SyncTestDialog : public QDialog {
public:
	SyncTestDialog(DockBackend &backend, const std::string &device_id, const std::string &display_name,
		       QWidget *parent = nullptr);
	~SyncTestDialog() override;

	// Re-reads the test state and TV delay from the backend. A timer calls it
	// while the dialog is open.
	void refresh();

private:
	void toggle();

	DockBackend &backend_;
	std::string device_id_;
	QLabel *status_ = nullptr;
	QLabel *delay_ = nullptr;
	QPushButton *toggle_ = nullptr;
	QTimer *timer_ = nullptr;
};
