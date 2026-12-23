// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "cant-see-tv-dialog.hpp"

#include "network-probe.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPushButton>
#include <QVBoxLayout>

#include <thread>

#include "airplay/network_check.hpp"

namespace {

QString render_findings(const std::vector<airplay::Finding> &findings)
{
	QString html;
	for (const airplay::Finding &f : findings) {
		const char *tag = "Note";
		switch (f.severity) {
		case airplay::Severity::Problem:
			tag = "Problem";
			break;
		case airplay::Severity::Warning:
			tag = "Check";
			break;
		case airplay::Severity::Info:
			tag = "Note";
			break;
		case airplay::Severity::Ok:
			tag = "OK";
			break;
		}
		html += QStringLiteral("<p><b>%1:</b> %2").arg(QLatin1String(tag), QString::fromStdString(f.headline).toHtmlEscaped());
		if (!f.fix.empty()) {
			html += QStringLiteral("<br>Fix: %1").arg(QString::fromStdString(f.fix).toHtmlEscaped());
			if (f.add_by_ip_helps)
				html += QStringLiteral(" You can also use Add by IP below.");
		}
		html += QStringLiteral("</p>");
	}
	return html;
}

} // namespace

CantSeeTvDialog::CantSeeTvDialog(int displays_found, std::function<void()> add_by_ip, std::string helper_path,
				 QWidget *parent, std::function<int(const std::string &)> port_for)
	: QDialog(parent),
	  displays_found_(displays_found),
	  helper_path_(std::move(helper_path)),
	  port_for_(std::move(port_for))
{
	setWindowTitle(QStringLiteral("Can't see my TV?"));
	setObjectName(QStringLiteral("cantSeeTv"));
	setMinimumWidth(480);

	auto *intro = new QLabel(QStringLiteral(
		"This looks at your network and tells you what may hide the TV. It only reads; it changes nothing. "
		"If you know the TV's address, type it to also check that this PC can reach it."));
	intro->setWordWrap(true);

	ip_ = new QLineEdit;
	ip_->setObjectName(QStringLiteral("tvAddress"));
	ip_->setPlaceholderText(QStringLiteral("TV address (optional), for example 192.168.1.50"));
	check_ = new QPushButton(QStringLiteral("Check"));
	check_->setObjectName(QStringLiteral("runCheck"));
	check_->setDefault(true);
	auto *row = new QHBoxLayout;
	row->addWidget(ip_, 1);
	row->addWidget(check_);

	results_ = new QLabel;
	results_->setObjectName(QStringLiteral("results"));
	results_->setWordWrap(true);
	results_->setTextFormat(Qt::RichText);
	results_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	results_->setMinimumHeight(160);

	auto *add = new QPushButton(QStringLiteral("Add by IP..."));
	add->setObjectName(QStringLiteral("addByIp"));
	add->setToolTip(QStringLiteral("Add the TV by its address when discovery cannot find it"));
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	buttons->addButton(add, QDialogButtonBox::ActionRole);

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(intro);
	layout->addLayout(row);
	layout->addWidget(results_, 1);
	layout->addWidget(buttons);

	connect(check_, &QPushButton::clicked, this, [this] { run_check(); });
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(add, &QPushButton::clicked, this, [this, add_by_ip = std::move(add_by_ip)] {
		accept();
		if (add_by_ip)
			add_by_ip();
	});
}

CantSeeTvDialog::~CantSeeTvDialog()
{
	// Do not wait for the worker: it can take up to ~25 s. It drops its result.
	std::lock_guard<std::mutex> hold(relay_->lock);
	relay_->dialog = nullptr;
}

void CantSeeTvDialog::show_results(const QString &html)
{
	results_->setText(html);
	check_->setEnabled(true);
	running_ = false;
}

void CantSeeTvDialog::run_check()
{
	if (running_)
		return;
	const std::string ip = ip_->text().trimmed().toStdString();
	uint32_t parsed = 0;
	if (!ip.empty() && !airplay::parse_ipv4(ip, parsed)) {
		results_->setText(QStringLiteral("<p><b>Problem:</b> that is not a valid address. "
						 "Use four numbers with dots, for example 192.168.1.50.</p>"));
		return;
	}
	running_ = true;
	check_->setEnabled(false);
	results_->setText(QStringLiteral("Checking... this takes a few seconds."));
	{
		std::lock_guard<std::mutex> hold(relay_->lock);
		relay_->dialog = this;
	}
	const int displays = displays_found_;
	const int port = port_for_ ? port_for_(ip) : 0; // asked here: the rows belong to this thread
	std::thread([relay = relay_, ip, displays, helper = helper_path_, port] {
		const airplay::NetworkFacts facts = probe_network(ip, displays, helper, port);
		const QString html = render_findings(airplay::diagnose_network(facts));
		std::lock_guard<std::mutex> hold(relay->lock);
		if (!relay->dialog)
			return;
		QMetaObject::invokeMethod(
			relay->dialog,
			[dialog = relay->dialog, html] { dialog->show_results(html); },
			Qt::QueuedConnection);
	}).detach();
}
