// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "display-settings-dialog.hpp"
#include "check-delegate.hpp"

#include "airplay/lead_policy.hpp"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QWidget>
#include <QVBoxLayout>

using airplay::IdlePolicy;

namespace {

// Minor 3: mirrors AddDisplayDialog's check, but the field is optional here
// (empty means "found automatically").
bool valid_or_empty_ip(const QString &text)
{
	return text.isEmpty() || QHostAddress(text).protocol() != QAbstractSocket::UnknownNetworkLayerProtocol;
}

} // namespace

DisplaySettingsDialog::DisplaySettingsDialog(const airplay::DisplaySettings &display,
					     const std::vector<std::string> &locations,
					     const std::vector<std::string> &scenes, QWidget *parent)
	: QDialog(parent), original_(display)
{
	setWindowTitle(QStringLiteral("Display settings"));
	auto *form = new QFormLayout;

	name_ = new QLineEdit(QString::fromStdString(display.display_name));
	name_->setObjectName(QStringLiteral("name"));
	form->addRow(QStringLiteral("Name"), name_);

	location_ = new QComboBox;
	location_->setObjectName(QStringLiteral("location"));
	location_->setEditable(true);
	location_->addItem(QString());
	for (const std::string &l : locations)
		location_->addItem(QString::fromStdString(l));
	location_->setEditText(QString::fromStdString(display.location));
	location_->setToolTip(QStringLiteral("Displays with the same location are grouped in the dock, for example \"Meeting Room\"."));
	form->addRow(QStringLiteral("Location"), location_);

	auto_reconnect_ = new QCheckBox(QStringLiteral("Reconnect automatically after a drop"));
	auto_reconnect_->setObjectName(QStringLiteral("autoReconnect"));
	auto_reconnect_->setChecked(display.auto_reconnect);
	form->addRow(auto_reconnect_);

	send_audio_ = new QCheckBox(QStringLiteral("Send audio to this display"));
	send_audio_->setObjectName(QStringLiteral("sendAudio"));
	send_audio_->setChecked(display.audio_enabled);
	send_audio_->setToolTip(QStringLiteral(
		"Off: this display gets video only. Its volume is never touched."));
	form->addRow(send_audio_);

	set_volume_ = new QCheckBox(QStringLiteral("Set the receiver volume when connecting"));
	set_volume_->setObjectName(QStringLiteral("setVolume"));
	set_volume_->setChecked(display.volume_db.has_value());
	volume_ = new QDoubleSpinBox;
	volume_->setObjectName(QStringLiteral("volume"));
	volume_->setRange(airplay::kMinVolumeDb, airplay::kMaxVolumeDb);
	volume_->setSingleStep(0.5);
	volume_->setDecimals(1);
	volume_->setSuffix(QStringLiteral(" dB"));
	volume_->setValue(display.volume_db.value_or(-15.0));
	auto update_volume_enabled = [this] {
		const bool audio_on = send_audio_->isChecked();
		set_volume_->setEnabled(audio_on);
		volume_->setEnabled(audio_on && set_volume_->isChecked());
	};
	update_volume_enabled();
	connect(set_volume_, &QCheckBox::toggled, this, update_volume_enabled);
	connect(send_audio_, &QCheckBox::toggled, this, update_volume_enabled);
	form->addRow(set_volume_);
	form->addRow(QStringLiteral("Volume"), volume_);
	auto *volume_note = new QLabel(QStringLiteral(
		"Unchecked, the plugin never changes this receiver's volume. Unchecking it later leaves the TV at its current level."));
	volume_note->setWordWrap(true);
	form->addRow(volume_note);

	// Expert items sit in a collapsed "Advanced" group. Nothing is removed:
	// the widgets are still created and read in result_settings().
	auto *adv_form = new QFormLayout;
	ip_ = new QLineEdit(QString::fromStdString(display.manual_ip));
	ip_->setObjectName(QStringLiteral("ip"));
	ip_->setPlaceholderText(QStringLiteral("Found automatically"));
	port_ = new QSpinBox;
	port_->setObjectName(QStringLiteral("port"));
	port_->setRange(0, 65535);
	port_->setSpecialValueText(QStringLiteral("Standard (7000)"));
	port_->setValue(display.manual_port);
	adv_form->addRow(QStringLiteral("TV address (only if it is not found)"), ip_);
	adv_form->addRow(QStringLiteral("TV port"), port_);

	wifi_tolerant_ = new QCheckBox(QStringLiteral("This TV is on Wi-Fi (ride out short dropouts)"));
	wifi_tolerant_->setObjectName(QStringLiteral("wifiTolerant"));
	wifi_tolerant_->setChecked(display.wifi_tolerant);
	wifi_tolerant_->setToolTip(QStringLiteral(
		"Lets Automatic delay add a little extra margin for a TV on Wi-Fi. It has no effect when this TV or Global Settings has a fixed delay. Leave off for a TV on a network cable."));
	adv_form->addRow(wifi_tolerant_);

	tv_delay_ = new QSpinBox;
	tv_delay_->setObjectName(QStringLiteral("tvDelay"));
	// One step below the helper's 40 ms floor reads Auto (stored as 0), so a
	// fixed delay can never show a value the helper would silently raise.
	tv_delay_->setRange(airplay::kLeadFloorMs - 5, airplay::kLeadCeilingMs);
	tv_delay_->setSingleStep(5);
	tv_delay_->setSuffix(QStringLiteral(" ms"));
	tv_delay_->setSpecialValueText(QStringLiteral("Automatic (recommended)"));
	tv_delay_->setValue(display.latency_ms == 0 ? tv_delay_->minimum()
						     : std::clamp(display.latency_ms, airplay::kLeadFloorMs,
								  airplay::kLeadCeilingMs));
	tv_delay_->setToolTip(QStringLiteral(
		"How long to hold the picture and sound back so they stay together. Automatic works this out from OBS "
		"and is right for most TVs (a little more for Wi-Fi). If a fixed delay is too small, the sound crackles "
		"or drops out. The smallest fixed value is 40 ms."));
	adv_form->addRow(QStringLiteral("Sound and picture delay"), tv_delay_);

	lead_mode_ = new QComboBox;
	lead_mode_->setObjectName(QStringLiteral("leadMode"));
	lead_mode_->addItem(QStringLiteral("Only add delay when needed"), QString());
	lead_mode_->addItem(QStringLiteral("Add and remove delay as needed"), QStringLiteral("dynamic"));
	lead_mode_->setCurrentIndex(std::max(0, lead_mode_->findData(QString::fromStdString(display.lead_mode))));
	lead_mode_->setToolTip(QStringLiteral("What Automatic does when the sound starts to break up during a service. Helpers that support live changes adjust the delay within the session limit. Automatic may reconnect the TV when it needs more delay than that, and other helpers may reconnect it too."));
	const auto sync_mode = [this] { lead_mode_->setEnabled(tv_delay_->value() == tv_delay_->minimum()); };
	connect(tv_delay_, qOverload<int>(&QSpinBox::valueChanged), this, sync_mode);
	sync_mode();
	adv_form->addRow(QStringLiteral("Automatic delay style"), lead_mode_);

	audio_format_ = new QComboBox;
	audio_format_->setObjectName(QStringLiteral("audioFormat"));
	audio_format_->addItem(QStringLiteral("Automatic (recommended)"), QString());
	audio_format_->addItem(QStringLiteral("Best quality (ALAC)"), QStringLiteral("alac"));
	audio_format_->addItem(QStringLiteral("Small and fast (AAC-ELD)"), QStringLiteral("aac-eld"));
	audio_format_->setCurrentIndex(std::max(0, audio_format_->findData(QString::fromStdString(display.audio_format))));
	audio_format_->setToolTip(QStringLiteral(
		"Leave on Automatic. If you pick a format the TV does not support, you may hear noise or nothing, or the "
		"connection may drop. Takes effect the next time the TV connects."));
	adv_form->addRow(QStringLiteral("Sound format"), audio_format_);

	idle_ = new QComboBox;
	idle_->setObjectName(QStringLiteral("idle"));
	idle_->addItem(QStringLiteral("Stay connected"), static_cast<int>(IdlePolicy::StayConnected));
	idle_->addItem(QStringLiteral("Disconnect after minutes idle"), static_cast<int>(IdlePolicy::DisconnectAfterIdle));
	idle_->addItem(QStringLiteral("Disconnect when Overflow stops sending"),
		       static_cast<int>(IdlePolicy::DisconnectWhenOutputStops));
	idle_->setCurrentIndex(idle_->findData(static_cast<int>(display.idle_policy)));
	idle_minutes_ = new QSpinBox;
	idle_minutes_->setObjectName(QStringLiteral("idleMinutes"));
	idle_minutes_->setRange(1, 1440);
	idle_minutes_->setSuffix(QStringLiteral(" min"));
	idle_minutes_->setValue(display.idle_minutes);
	auto update_minutes = [this] {
		idle_minutes_->setEnabled(idle_->currentData().toInt() == static_cast<int>(IdlePolicy::DisconnectAfterIdle));
	};
	update_minutes();
	connect(idle_, &QComboBox::currentIndexChanged, this, update_minutes);
	form->addRow(QStringLiteral("When nothing is happening"), idle_);
	form->addRow(QStringLiteral("Wait this long"), idle_minutes_);
	auto *idle_note = new QLabel(QStringLiteral(
		"Nothing is happening when OBS is not streaming or recording and the live scene has not changed."));
	idle_note->setWordWrap(true);
	form->addRow(idle_note);

	skip_scenes_ = new QListWidget;
	skip_scenes_->setObjectName(QStringLiteral("skipScenes"));
	fix_item_check_boxes(skip_scenes_);
	const auto add_scene = [this, &display](const std::string &name, bool missing) {
		const QString text = QString::fromStdString(name);
		auto *item = new QListWidgetItem(missing ? text + QStringLiteral(" (not in this scene collection)") : text);
		item->setData(Qt::UserRole, text);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		const bool checked = std::find(display.skip_scenes.begin(), display.skip_scenes.end(), name) !=
				     display.skip_scenes.end();
		item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
		skip_scenes_->addItem(item);
	};
	for (const std::string &name : scenes)
		add_scene(name, false);
	// A saved scene that OBS does not list (renamed, or another collection)
	// stays checked until the operator unchecks it.
	for (const std::string &name : display.skip_scenes)
		if (std::find(scenes.begin(), scenes.end(), name) == scenes.end())
			add_scene(name, true);
	skip_scenes_->setMaximumHeight(skip_scenes_->fontMetrics().height() * 7);
	skip_scenes_->setToolTip(QStringLiteral(
		"Tick a scene that shows this TV on camera. The TV disconnects while that scene is live."));
	form->addRow(QStringLiteral("Disconnect this TV during these scenes"), skip_scenes_);
	auto *skip_note = new QLabel(QStringLiteral(
		"Streaming and recording are not affected. The TV reconnects when you switch to any other "
		"scene (after a short pause). If you rename a scene, tick it again."));
	skip_note->setWordWrap(true);
	form->addRow(skip_note);

	clear_password_ = new QCheckBox(QStringLiteral("Forget the saved TV password"));
	clear_password_->setObjectName(QStringLiteral("clearPassword"));
	clear_password_->setVisible(!display.password_protected.empty());
	form->addRow(clear_password_);

	// Collapsed unless a saved Advanced value differs from its default, so an
	// expert setting is never hidden from the person who set it.
	auto *advanced = new QWidget;
	advanced->setObjectName(QStringLiteral("advancedGroup"));
	advanced->setLayout(adv_form);
	const bool advanced_in_use = !display.manual_ip.empty() || display.manual_port != 0 || display.wifi_tolerant ||
				     display.latency_ms != 0 || !display.lead_mode.empty() || !display.audio_format.empty();
	advanced->setVisible(advanced_in_use);
	auto *advanced_toggle = new QToolButton;
	advanced_toggle->setObjectName(QStringLiteral("advancedToggle"));
	advanced_toggle->setText(QStringLiteral("Advanced"));
	advanced_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	advanced_toggle->setAutoRaise(true);
	advanced_toggle->setCheckable(true);
	advanced_toggle->setChecked(advanced_in_use);
	advanced_toggle->setArrowType(advanced_in_use ? Qt::DownArrow : Qt::RightArrow);
	connect(advanced_toggle, &QToolButton::toggled, this, [advanced, advanced_toggle](bool open) {
		advanced->setVisible(open);
		advanced_toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
	});
	form->addRow(advanced_toggle);
	form->addRow(advanced);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
	ok->setEnabled(valid_or_empty_ip(ip_->text().trimmed()));
	connect(ip_, &QLineEdit::textChanged, ok, [ok](const QString &text) { ok->setEnabled(valid_or_empty_ip(text.trimmed())); });
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(buttons);
}

airplay::DisplaySettings DisplaySettingsDialog::result_settings() const
{
	airplay::DisplaySettings r = original_;
	const std::string name = name_->text().trimmed().toStdString();
	if (!name.empty())
		r.display_name = name;
	r.location = location_->currentText().trimmed().toStdString();
	r.auto_reconnect = auto_reconnect_->isChecked();
	r.audio_enabled = send_audio_->isChecked();
	r.volume_db = set_volume_->isChecked() ? std::optional<double>(volume_->value()) : std::nullopt;
	r.manual_ip = ip_->text().trimmed().toStdString();
	r.manual_port = r.manual_ip.empty() ? 0 : port_->value();
	r.wifi_tolerant = wifi_tolerant_->isChecked();
	r.latency_ms = tv_delay_->value() == tv_delay_->minimum() ? 0 : tv_delay_->value();
	r.lead_mode = lead_mode_->currentData().toString().toStdString();
	r.audio_format = audio_format_->currentData().toString().toStdString();
	r.idle_policy = static_cast<IdlePolicy>(idle_->currentData().toInt());
	r.idle_minutes = idle_minutes_->value();
	r.skip_scenes.clear();
	for (int i = 0; i < skip_scenes_->count(); ++i) {
		const QListWidgetItem *item = skip_scenes_->item(i);
		if (item->checkState() == Qt::Checked)
			r.skip_scenes.push_back(item->data(Qt::UserRole).toString().toStdString());
	}
	return r;
}

bool DisplaySettingsDialog::clear_password() const
{
	return clear_password_->isChecked();
}
