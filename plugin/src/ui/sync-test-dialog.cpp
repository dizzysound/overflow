// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "sync-test-dialog.hpp"

#include "airplay/sync_test.hpp"
#include "dock-backend.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

SyncTestDialog::SyncTestDialog(DockBackend &backend, const std::string &device_id, const std::string &display_name,
			       QWidget *parent)
	: QDialog(parent), backend_(backend), device_id_(device_id)
{
	setObjectName(QStringLiteral("syncTestDialog"));
	setWindowTitle(QStringLiteral("Test this TV"));
	setAttribute(Qt::WA_DeleteOnClose);
	auto *layout = new QVBoxLayout(this);

	auto *name = new QLabel(QString::fromStdString(display_name));
	name->setTextFormat(Qt::PlainText);
	QFont bold = name->font();
	bold.setBold(true);
	name->setFont(bold);
	layout->addWidget(name);

	auto *help = new QLabel(QString::fromStdString(airplay::sync_test_instructions()));
	help->setTextFormat(Qt::PlainText);
	help->setWordWrap(true);
	help->setMinimumWidth(380);
	layout->addWidget(help);

	status_ = new QLabel;
	status_->setObjectName(QStringLiteral("syncTestStatus"));
	status_->setTextFormat(Qt::PlainText);
	status_->setWordWrap(true);
	layout->addWidget(status_);

	delay_ = new QLabel;
	delay_->setObjectName(QStringLiteral("syncTestDelay"));
	delay_->setTextFormat(Qt::PlainText);
	delay_->setWordWrap(true);
	layout->addWidget(delay_);

	toggle_ = new QPushButton;
	toggle_->setObjectName(QStringLiteral("syncTestToggle"));
	auto *buttons = new QDialogButtonBox;
	buttons->addButton(toggle_, QDialogButtonBox::ActionRole);
	buttons->addButton(QDialogButtonBox::Close);
	layout->addWidget(buttons);

	connect(toggle_, &QPushButton::clicked, this, [this] { toggle(); });
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

	timer_ = new QTimer(this);
	connect(timer_, &QTimer::timeout, this, [this] { refresh(); });
	timer_->start(500);
	refresh();
}

SyncTestDialog::~SyncTestDialog()
{
	// Closing the dialog must not leave a test running on the TV.
	backend_.stop_sync_test(device_id_);
}

void SyncTestDialog::toggle()
{
	if (backend_.sync_test_status(device_id_).running)
		backend_.stop_sync_test(device_id_);
	else
		backend_.start_sync_test(device_id_);
	refresh();
}

void SyncTestDialog::refresh()
{
	const airplay::SyncTestStatus st = backend_.sync_test_status(device_id_);
	QString text;
	if (st.running)
		text = QStringLiteral("Test running (ends by itself after %1 seconds).").arg(st.seconds);
	else
		text = QString::fromStdString(airplay::sync_test_result_text(st));
	status_->setText(text);
	status_->setVisible(!text.isEmpty());
	delay_->setText(QString::fromStdString(backend_.sync_test_delay_text(device_id_)));
	toggle_->setText(st.running ? QStringLiteral("Stop test") : QStringLiteral("Start test"));
}
