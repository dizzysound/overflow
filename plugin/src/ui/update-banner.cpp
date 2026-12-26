// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "update-banner.hpp"

#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kHelperTimeoutMs = 20000; // the helper gives up by itself after 15 s
constexpr int kStartDelayMs = 8000;
constexpr int kRecheckMs = 60 * 60 * 1000;

} // namespace

UpdateBanner::UpdateBanner(DockBackend *backend, QWidget *parent) : QFrame(parent), backend_(backend)
{
	setObjectName(QStringLiteral("updateBanner"));
	setFrameShape(QFrame::StyledPanel);
	hide();

	title_ = new QLabel;
	title_->setObjectName(QStringLiteral("updateTitle"));
	QFont f = title_->font();
	f.setBold(true);
	title_->setFont(f);

	whats_new_ = new QPushButton(QStringLiteral("What's new"));
	whats_new_->setObjectName(QStringLiteral("updateWhatsNew"));
	whats_new_->setCheckable(true);
	download_ = new QPushButton(QStringLiteral("Download"));
	download_->setObjectName(QStringLiteral("updateDownload"));
	skip_ = new QPushButton(QStringLiteral("Skip this version"));
	skip_->setObjectName(QStringLiteral("updateSkip"));
	later_ = new QPushButton(QStringLiteral("Later"));
	later_->setObjectName(QStringLiteral("updateLater"));

	notes_ = new QPlainTextEdit;
	notes_->setObjectName(QStringLiteral("updateNotes"));
	notes_->setReadOnly(true);
	notes_->setMaximumHeight(140);
	notes_->hide();

	auto *row = new QHBoxLayout;
	row->addWidget(whats_new_);
	row->addWidget(download_);
	row->addWidget(skip_);
	row->addWidget(later_);
	row->addStretch();
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->addWidget(title_);
	layout->addLayout(row);
	layout->addWidget(notes_);

	connect(whats_new_, &QPushButton::toggled, notes_, &QWidget::setVisible);
	connect(download_, &QPushButton::clicked, this, [this] {
		// Only a github.com release page is ever opened.
		if (have_release_ && airplay::is_trusted_release_url(release_.page_url))
			QDesktopServices::openUrl(QUrl(QString::fromStdString(release_.page_url)));
	});
	connect(skip_, &QPushButton::clicked, this, [this] {
		if (!have_release_)
			return;
		airplay::GlobalSettings g = backend_->settings().global;
		g.skipped_update_version = release_.version;
		backend_->update_global(g);
		update_visibility();
	});
	connect(later_, &QPushButton::clicked, this, [this] {
		if (have_release_)
			later_version_ = release_.version;
		update_visibility();
	});
}

void UpdateBanner::start_auto_checks()
{
	if (timer_)
		return;
	timer_ = new QTimer(this);
	connect(timer_, &QTimer::timeout, this, [this] { auto_check_tick(); });
	timer_->start(kRecheckMs);
	// One check per OBS start (the notice would otherwise vanish on every
	// restart), a little after launch so it never delays OBS's own startup.
	QTimer::singleShot(kStartDelayMs, this, [this] {
		if (backend_->settings().global.check_updates)
			run_check({}, false);
	});
}

void UpdateBanner::auto_check_tick()
{
	const airplay::GlobalSettings &g = backend_->settings().global;
	if (airplay::update_check_due(g.check_updates, QDateTime::currentSecsSinceEpoch(), g.last_update_check))
		run_check({}, false);
}

void UpdateBanner::check_now(std::function<void(QString)> done, std::optional<bool> include_beta)
{
	run_check(std::move(done), true, include_beta);
}

void UpdateBanner::run_check(std::function<void(QString)> done, bool manual, std::optional<bool> include_beta)
{
	if (checking_) {
		if (done)
			done(QStringLiteral("A check is already running."));
		return;
	}
	checking_ = true;
	if (!manual) {
		// Record the attempt now: a timeout or an HTTP error must not make the
		// hourly timer ask GitHub again before a day has passed.
		airplay::GlobalSettings g = backend_->settings().global;
		g.last_update_check = QDateTime::currentSecsSinceEpoch();
		backend_->update_global(g);
	}
	QPointer<UpdateBanner> self(this);
	fetch([self, manual, include_beta, done = std::move(done)](bool ok, std::string body) {
		if (!self)
			return;
		self->checking_ = false;
		self->on_reply(ok, body, manual, include_beta, done);
	});
}

void UpdateBanner::fetch(Reply reply)
{
	if (fetcher_) {
		fetcher_(std::move(reply));
		return;
	}
	const std::string helper = backend_->helper_path();
	if (helper.empty()) {
		reply(false, "overflow-helper was not found");
		return;
	}
	// The helper makes the request: OBS ships Qt without its TLS plugins on
	// Windows and macOS, so Qt itself cannot open an HTTPS address there.
	auto *p = new QProcess(this);
	auto *timeout = new QTimer(p);
	timeout->setSingleShot(true);
	connect(timeout, &QTimer::timeout, p, &QProcess::kill);
	connect(p, &QProcess::errorOccurred, this, [p, reply](QProcess::ProcessError e) {
		if (e != QProcess::FailedToStart)
			return; // finished follows
		p->deleteLater();
		reply(false, "overflow-helper did not start");
	});
	connect(p, &QProcess::finished, this, [p, reply](int code, QProcess::ExitStatus status) {
		const bool ok = status == QProcess::NormalExit && code == 0;
		const QByteArray out = ok ? p->readAllStandardOutput() : p->readAllStandardError().trimmed().left(200);
		p->deleteLater();
		reply(ok, out.toStdString());
	});
	timeout->start(kHelperTimeoutMs);
	p->start(QString::fromStdString(helper), {QStringLiteral("-list-releases")}, QIODevice::ReadOnly);
}

void UpdateBanner::on_reply(bool ok, const std::string &body, bool manual, std::optional<bool> include_beta,
			    const std::function<void(QString)> &done)
{
	if (ok) {
		airplay::GlobalSettings g = backend_->settings().global;
		g.last_update_check = QDateTime::currentSecsSinceEpoch();
		backend_->update_global(g);
		releases_ = body;
		select_release();
	}
	// The answer is for what the dialog shows; the dock keeps the saved choice.
	airplay::ReleaseInfo asked;
	const bool found = ok && airplay::pick_latest_release(
					 body, include_beta.value_or(backend_->settings().global.include_beta), &asked);
	// An explicit "Check now" brings back a postponed notice for the release it found.
	if (manual && found && have_release_ && release_.version == asked.version)
		later_version_.clear();
	update_visibility();
	if (!done)
		return;
	if (!ok) {
		done(body.empty() ? QStringLiteral("Could not reach GitHub. Try again later.")
				  : QStringLiteral("Could not check for updates: %1").arg(QString::fromStdString(body)));
		return;
	}
	if (!found) {
		done(QStringLiteral("No release information found."));
		return;
	}
	airplay::Version current, latest;
	const bool newer = airplay::parse_version(backend_->plugin_version(), &current) &&
			   airplay::parse_version(asked.version, &latest) && airplay::compare_versions(latest, current) > 0;
	const QString version = QString::fromStdString(asked.version);
	if (!newer)
		done(QStringLiteral("Overflow is up to date."));
	else if (!airplay::update_banner_visible(current, asked, backend_->settings().global.skipped_update_version,
						 later_version_))
		done(QStringLiteral("Overflow %1 is available. You skipped it or chose Later.").arg(version));
	else if (have_release_ && release_.version == asked.version)
		done(QStringLiteral("Overflow %1 is available. See the Overflow dock.").arg(version));
	else
		done(QStringLiteral("Overflow %1 is available. Click OK to show it in the Overflow dock.").arg(version));
}

void UpdateBanner::select_release()
{
	airplay::ReleaseInfo info;
	have_release_ = airplay::pick_latest_release(releases_, backend_->settings().global.include_beta, &info);
	if (have_release_)
		release_ = info;
}

void UpdateBanner::refresh()
{
	// Settings changed (for example Include beta versions).
	select_release();
	update_visibility();
}

void UpdateBanner::update_visibility()
{
	airplay::Version current;
	const bool known = airplay::parse_version(backend_->plugin_version(), &current);
	const bool show = known && have_release_ &&
			  airplay::update_banner_visible(current, release_, backend_->settings().global.skipped_update_version,
							 later_version_);
	if (show) {
		title_->setText(QStringLiteral("Overflow %1 is available").arg(QString::fromStdString(release_.version)));
		notes_->setPlainText(QString::fromStdString(release_.notes));
		whats_new_->setEnabled(!release_.notes.empty());
		download_->setEnabled(airplay::is_trusted_release_url(release_.page_url));
	} else {
		notes_->hide();
		whats_new_->setChecked(false);
	}
	setVisible(show);
}
