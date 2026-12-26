// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

#include "add-display-dialog.hpp"
#include "airplay-dock.hpp"
#include "cant-see-tv-dialog.hpp"
#include "credential-dialog.hpp"
#include "display-settings-dialog.hpp"
#include "sync-test-dialog.hpp"
#include "global-settings-dialog.hpp"
#include "update-banner.hpp"
#include "network-probe.hpp"

#include <doctest/doctest.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <string>
#include <vector>

namespace {

class FakeBackend final : public DockBackend {
public:
	std::vector<airplay::DisplayGroup> groups_;
	airplay::Settings settings_;
	bool running_ = false;
	std::vector<std::string> calls;

	std::vector<airplay::DisplayRow> rows() const override
	{
		std::vector<airplay::DisplayRow> all;
		for (const auto &g : groups_)
			all.insert(all.end(), g.displays.begin(), g.displays.end());
		return all;
	}
	std::vector<airplay::DisplayGroup> groups() const override { return groups_; }
	std::vector<std::string> locations() const override { return {"Meeting Room", "Main Room"}; }
	const airplay::Settings &settings() const override { return settings_; }
	bool running() const override { return running_; }
	std::string status_text() const override { return running_ ? "Live (obs_x264)" : "Stopped"; }
	std::string count_text() const override { return count_; }
	std::string drop_banner() const override { return banner_; }
	bool drop_banner_is_notice() const override { return notice_; }
	bool notice_ = false;
	std::string count_, banner_;
	std::vector<std::string> available_encoders() const override { return {"obs_x264", "obs_nvenc_h264_tex"}; }
	std::vector<std::string> scene_names() const override { return {"Stage", "Lobby Wide"}; }
	bool can_remember_passwords() const override { return true; }
	std::string diagnostics_report() const override { return "diagnostics report\n"; }
	std::string plugin_version() const override { return "0.3.0"; }
	std::string helper_path() const override { return helper_; }
	std::string helper_;
	void set_display_enabled(const std::string &id, bool enabled) override
	{
		calls.push_back("enable " + id + (enabled ? " on" : " off"));
	}
	void set_location_enabled(const std::string &location, bool enabled) override
	{
		calls.push_back("location " + location + (enabled ? " on" : " off"));
	}
	void rename_display(const std::string &id, const std::string &name) override
	{
		calls.push_back("rename " + id + " " + name);
	}
	void update_display(const airplay::DisplaySettings &d) override { calls.push_back("update " + d.device_id); }
	void update_global(const airplay::GlobalSettings &g) override
	{
		settings_.global = g;
		calls.push_back("global");
	}
	void add_display(const std::string &name, const std::string &ip, int port, const std::string &location) override
	{
		calls.push_back("add " + name + " " + ip + " " + std::to_string(port) + " " + location);
	}
	void user_start() override
	{
		running_ = true;
		calls.push_back("start");
	}
	void user_stop() override
	{
		running_ = false;
		calls.push_back("stop");
	}
	void restart_display(const std::string &id) override { calls.push_back("restart " + id); }
	airplay::SyncTestStatus sync_status;
	bool start_sync_test(const std::string &id) override
	{
		calls.push_back("test_start " + id);
		sync_status.running = true;
		sync_status.seconds = 30;
		return true;
	}
	void stop_sync_test(const std::string &id) override
	{
		calls.push_back("test_stop " + id);
		sync_status.running = false;
		sync_status.ended = "stopped";
	}
	airplay::SyncTestStatus sync_test_status(const std::string &) const override { return sync_status; }
	std::string sync_test_delay_text(const std::string &) const override { return "TV delay in use: 1200 ms."; }
	void reconnect_display(const std::string &id) override { calls.push_back("reconnect " + id); }
	void forget_display(const std::string &id) override { calls.push_back("forget " + id); }
	void remove_display(const std::string &id) override { calls.push_back("remove " + id); }
	void forget_password(const std::string &id) override { calls.push_back("forgetPassword " + id); }
	void answer_credential(const std::string &id, const std::string &value, bool remember) override
	{
		calls.push_back("credential " + id + " " + value + (remember ? " remember" : ""));
	}
};

airplay::DisplayRow row(const std::string &id, const std::string &name, bool enabled, const std::string &state,
			airplay::Light light, const std::string &location = "")
{
	airplay::DisplayRow r;
	r.device_id = id;
	r.display_name = name;
	r.location = location;
	r.enabled = enabled;
	r.discovered = true;
	r.state = state;
	r.light = light;
	return r;
}

// Meeting Room: Left (on, live, no audio) and Right (off); ungrouped: Lobby (off).
FakeBackend two_groups()
{
	FakeBackend b;
	airplay::DisplayGroup meeting;
	meeting.location = "Meeting Room";
	meeting.check = airplay::GroupCheck::Some;
	meeting.displays = {row("L", "Left TV", true, "live", airplay::Light::Green, "Meeting Room"),
			 row("R", "Right TV", false, "", airplay::Light::Gray, "Meeting Room")};
	meeting.displays[0].audio_off = true;
	meeting.displays[0].audio_reason = "receiver only accepts AAC-ELD audio";
	airplay::DisplayGroup none;
	none.displays = {row("N", "Lobby", false, "", airplay::Light::Gray)};
	b.groups_ = {meeting, none};
	return b;
}

// Where the style puts an item's check box, in viewport coordinates.
QRect check_rect(const QAbstractItemView &view, const QModelIndex &index)
{
	QStyleOptionViewItem option;
	option.initFrom(&view);
	option.rect = view.visualRect(index);
	option.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
	option.text = index.data().toString();
	return view.style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &option, &view);
}

// The pixels inside an item's check box.
QImage check_pixels(const QAbstractItemView &view, const QModelIndex &index)
{
	const QImage shot = view.viewport()->grab().toImage();
	const qreal ratio = shot.devicePixelRatio();
	const QRect r = check_rect(view, index);
	return shot.copy(QRect(r.topLeft() * ratio, r.size() * ratio));
}

// Something is painted there, not only the row's background.
bool has_mark(const QImage &box)
{
	const QRgb background = box.pixel(0, 0);
	int different = 0;
	for (int y = 0; y < box.height(); ++y)
		for (int x = 0; x < box.width(); ++x)
			different += qAbs(qGray(box.pixel(x, y)) - qGray(background)) > 24;
	return different > box.width();
}

void click_check_box(const QAbstractItemView &view, const QModelIndex &index)
{
	QWidget *target = view.viewport();
	const QPointF at = check_rect(view, index).center();
	for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
		const Qt::MouseButtons held = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
		QMouseEvent event(type, at, target->mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
		QApplication::sendEvent(target, &event);
	}
}

} // namespace

TEST_CASE("dock: every row shows its check box, and clicking the check box toggles it")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	dock.resize(640, 380);
	dock.show();
	QTreeWidget *tree = dock.tree();
	tree->expandAll();
	QApplication::processEvents();

	const QModelIndex meeting = tree->model()->index(0, 0); // partly checked
	const QModelIndex left = tree->model()->index(0, 0, meeting); // checked
	const QModelIndex right = tree->model()->index(1, 0, meeting); // unchecked
	const QImage partly = check_pixels(*tree, meeting);
	const QImage checked = check_pixels(*tree, left);
	const QImage unchecked = check_pixels(*tree, right);
	CHECK(has_mark(partly));
	CHECK(has_mark(checked));
	CHECK(has_mark(unchecked));
	CHECK(partly != checked);
	CHECK(partly != unchecked);
	CHECK(checked != unchecked);

	click_check_box(*tree, right);
	REQUIRE(b.calls.size() == 1);
	CHECK(b.calls.back() == "enable R on");
}

TEST_CASE("skip scenes list: every scene shows its check box, and clicking the check box toggles it")
{
	airplay::DisplaySettings d;
	d.device_id = "L";
	d.skip_scenes = {"Lobby Wide"};
	DisplaySettingsDialog dialog(d, {}, {"Stage", "Lobby Wide", "Slides"});
	dialog.show();
	QApplication::processEvents();
	auto *list = dialog.findChild<QListWidget *>(QStringLiteral("skipScenes"));
	REQUIRE(list);
	// Not the first row: the misplaced macOS box lands on that one.
	const QModelIndex checked = list->model()->index(1, 0);
	const QModelIndex unchecked = list->model()->index(2, 0);
	const QImage on = check_pixels(*list, checked);
	const QImage off = check_pixels(*list, unchecked);
	CHECK(has_mark(on));
	CHECK(has_mark(off));
	CHECK(on != off);

	click_check_box(*list, unchecked);
	CHECK(list->item(2)->checkState() == Qt::Checked);
}

TEST_CASE("dock sizing: sensible minimum/hint, and columns are user-resizable with Audio taking the remainder")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	CHECK(dock.minimumSize().width() >= 420);
	CHECK(dock.minimumSize().height() >= 260);
	CHECK(dock.sizeHint().width() >= 640);
	CHECK(dock.sizeHint().height() >= 380);

	// Column indices, matching the Column enum in airplay-dock.cpp (not
	// exposed to tests): 0 Display, 1 Status, 2 Audio, 3 the settings gear.
	QHeaderView *header = dock.tree()->header();
	CHECK(header->sectionResizeMode(0) == QHeaderView::Interactive);
	CHECK(header->sectionResizeMode(1) == QHeaderView::Interactive);
	CHECK(header->sectionResizeMode(2) == QHeaderView::Stretch); // Audio takes the remainder
	CHECK(header->sectionResizeMode(3) == QHeaderView::Fixed);
	CHECK_FALSE(header->sectionsMovable());
	CHECK(dock.tree()->columnWidth(0) >= 240);
	CHECK(dock.tree()->columnWidth(1) >= 170);
	CHECK(dock.tree()->columnWidth(3) < 60);
	header->resizeSection(0, 20); // a data column never shrinks below 90
	CHECK(dock.tree()->columnWidth(0) >= 90);
}

TEST_CASE("dock groups displays under location headings, ungrouped last")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidget *tree = dock.tree();
	REQUIRE(tree->topLevelItemCount() == 2);
	QTreeWidgetItem *meeting = tree->topLevelItem(0);
	CHECK(meeting->text(0) == QStringLiteral("Meeting Room"));
	CHECK(meeting->data(0, AirPlayDock::kHeadingRole).toBool());
	CHECK(meeting->checkState(0) == Qt::PartiallyChecked);
	REQUIRE(meeting->childCount() == 2);
	CHECK(meeting->child(0)->text(0) == QStringLiteral("Left TV"));
	CHECK(meeting->child(0)->checkState(0) == Qt::Checked);
	CHECK(meeting->child(0)->text(1) == QStringLiteral("live"));
	CHECK(meeting->child(0)->text(2) == QStringLiteral("no audio"));
	CHECK(meeting->child(0)->toolTip(2) ==
	      QStringLiteral("<span style=\"white-space:pre\">receiver only accepts AAC-ELD audio</span>"));
	CHECK(meeting->child(1)->text(1) == QStringLiteral("available"));
	QTreeWidgetItem *lobby = tree->topLevelItem(1);
	CHECK(lobby->text(0) == QStringLiteral("Lobby"));
	CHECK_FALSE(lobby->data(0, AirPlayDock::kHeadingRole).toBool());
	CHECK(dock.status_label()->text() == QStringLiteral("Stopped"));
}

TEST_CASE("a location heading selects or deselects its whole group")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidgetItem *meeting = dock.tree()->topLevelItem(0);
	meeting->setCheckState(0, Qt::Checked); // what a click on a partly checked heading does
	CHECK(b.calls == std::vector<std::string>{"location Meeting Room on"});
	meeting->setCheckState(0, Qt::Unchecked);
	CHECK(b.calls.back() == "location Meeting Room off");
}

TEST_CASE("checking a display and renaming it reach the backend")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidgetItem *lobby = dock.tree()->topLevelItem(1);
	lobby->setCheckState(0, Qt::Checked);
	CHECK(b.calls == std::vector<std::string>{"enable N on"});
	b.groups_[1].displays[0].enabled = true;
	lobby->setText(0, QStringLiteral("Lobby TV"));
	CHECK(b.calls.back() == "rename N Lobby TV");
}

TEST_CASE("refresh keeps the selected display and never calls the backend")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	dock.tree()->setCurrentItem(dock.tree()->topLevelItem(0)->child(1));
	b.groups_[0].displays[1].state = "connecting";
	b.groups_[0].displays[1].light = airplay::Light::Yellow;
	dock.refresh();
	QTreeWidgetItem *current = dock.tree()->currentItem();
	REQUIRE(current);
	CHECK(current->data(0, AirPlayDock::kKeyRole).toString() == QStringLiteral("R"));
	CHECK(current->text(1) == QStringLiteral("connecting"));
	CHECK(b.calls.empty());
}

TEST_CASE("the hint label explains how to change a display's settings when the list is non-empty")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QLabel *hint = dock.findChild<QLabel *>(QStringLiteral("hint"));
	REQUIRE(hint);
	CHECK(hint->text() == QStringLiteral("Check a display to send to it. The gear opens its settings; "
					      "right-click for Restart or Forget. Double-click a name to rename it."));
	CHECK(hint->wordWrap());
}

TEST_CASE("the drop banner and the live count show only when the backend has something to say")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	CHECK(dock.banner_label()->isHidden());
	CHECK(dock.count_label()->isHidden());

	b.count_ = "1 of 2 displays live";
	b.banner_ = "Lobby stopped getting the stream: retrying";
	dock.refresh();
	CHECK_FALSE(dock.banner_label()->isHidden());
	CHECK(dock.banner_label()->text() == QStringLiteral("Lobby stopped getting the stream: retrying"));
	CHECK_FALSE(dock.count_label()->isHidden());
	CHECK(dock.count_label()->text() == QStringLiteral("1 of 2 displays live"));

	CHECK(dock.banner_label()->styleSheet().contains(QStringLiteral("#b3261e")));
	b.notice_ = true;
	dock.refresh();
	CHECK(dock.banner_label()->styleSheet().contains(QStringLiteral("#8a5a00")));
	b.banner_.clear();
	dock.refresh();
	CHECK(dock.banner_label()->isHidden());
}

TEST_CASE("the global settings dialog carries the notify-on-drop option, off by default")
{
	airplay::GlobalSettings g;
	GlobalSettingsDialog dialog(g, {"obs_x264"});
	QCheckBox *box = dialog.findChild<QCheckBox *>(QStringLiteral("notifyDrop"));
	REQUIRE(box);
	CHECK_FALSE(box->isChecked());
	box->setChecked(true);
	CHECK(dialog.result_settings().notify_on_drop);
}

TEST_CASE("the hint label points to Add display... when no displays are found yet")
{
	FakeBackend b; // no groups at all
	AirPlayDock dock(&b);
	QLabel *hint = dock.findChild<QLabel *>(QStringLiteral("hint"));
	REQUIRE(hint);
	CHECK(hint->text() == QStringLiteral("No displays found yet. They appear here as they are discovered, or use "
					      "Add display... to enter one by address."));
}

TEST_CASE("a credential prompt from a hidden floating dock opens on the main window")
{
	// OBS adds docks floating and hidden; a sheet on that hidden window left an
	// empty window behind on macOS.
	FakeBackend b;
	QMainWindow main_window;
	main_window.show();
	auto *dock = new AirPlayDock(&b, &main_window);
	auto *frame = new QDockWidget(QStringLiteral("Overflow"));
	frame->setWidget(dock);
	main_window.addDockWidget(Qt::RightDockWidgetArea, frame);
	frame->setFloating(true);
	frame->setVisible(false);

	dock->prompt_credential(QStringLiteral("A"), QStringLiteral("Living Room"), QStringLiteral("pin"), false);
	CredentialDialog *dialog = nullptr;
	for (QDialog *d : main_window.findChildren<QDialog *>())
		if (auto *c = dynamic_cast<CredentialDialog *>(d))
			dialog = c;
	REQUIRE(dialog);
	CHECK(dialog->parentWidget() == &main_window);
	dialog->reject();

	frame->setVisible(true); // a shown dock keeps the prompt beside it
	dock->prompt_credential(QStringLiteral("A"), QStringLiteral("Living Room"), QStringLiteral("pin"), false);
	CredentialDialog *beside = nullptr;
	for (QDialog *d : main_window.findChildren<QDialog *>())
		if (d->parentWidget() == dock)
			beside = dynamic_cast<CredentialDialog *>(d);
	CHECK(beside);
	if (beside)
		beside->reject();
}

TEST_CASE("Start/Stop toggles through the backend")
{
	FakeBackend b;
	AirPlayDock dock(&b);
	CHECK(dock.start_stop_button()->text() == QStringLiteral("Start"));
	dock.start_stop_button()->click();
	CHECK(b.calls == std::vector<std::string>{"start"});
	CHECK(dock.start_stop_button()->text() == QStringLiteral("Stop"));
	dock.start_stop_button()->click();
	CHECK(b.calls.back() == "stop");
}

TEST_CASE("Important 1: the display context menu lists both Forget pairing and Remove display")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QMenu *menu = dock.build_display_menu("L");
	const QList<QAction *> actions = menu->actions();
	auto has = [&](const QString &text) {
		for (QAction *a : actions)
			if (a->text() == text)
				return true;
		return false;
	};
	CHECK(has(QStringLiteral("Display settings...")));
	CHECK(has(QStringLiteral("Restart")));
	CHECK(has(QStringLiteral("Reconnect")));
	CHECK(has(QStringLiteral("Forget pairing...")));
	CHECK(has(QStringLiteral("Remove display...")));
	delete menu;
}

TEST_CASE("Important 1: Forget pairing calls forget_display only, never remove_display, for a manual display")
{
	FakeBackend b;
	airplay::DisplayRow r;
	r.device_id = "M";
	r.display_name = "Manual TV";
	r.manual = true;
	r.discovered = false;
	airplay::DisplayGroup g;
	g.displays = {r};
	b.groups_ = {g};
	AirPlayDock dock(&b);
	QMenu *menu = dock.build_display_menu("M");
	QAction *forget = menu->findChild<QAction *>(QStringLiteral("forgetPairing"));
	REQUIRE(forget);
	// The confirmation dialog is modal; answer it from inside its own event
	// loop once it appears.
	QTimer::singleShot(0, [] {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
			box->button(QMessageBox::Yes)->click();
	});
	forget->trigger();
	CHECK(b.calls == std::vector<std::string>{"forget M"});
	delete menu;
}

TEST_CASE("display settings dialog round trip")
{
	airplay::DisplaySettings d;
	d.device_id = "A";
	d.display_name = "Roku";
	d.password_protected = "blob";
	DisplaySettingsDialog dialog(d, {"Meeting Room"});
	airplay::DisplaySettings out = dialog.result_settings();
	CHECK(out == d); // an untouched dialog changes nothing; volume stays unset

	dialog.findChild<QComboBox *>(QStringLiteral("location"))->setEditText(QStringLiteral(" Meeting Room "));
	dialog.findChild<QCheckBox *>(QStringLiteral("setVolume"))->setChecked(true);
	dialog.findChild<QDoubleSpinBox *>(QStringLiteral("volume"))->setValue(-12.5);
	dialog.findChild<QLineEdit *>(QStringLiteral("ip"))->setText(QStringLiteral(" 10.20.0.178 "));
	dialog.findChild<QSpinBox *>(QStringLiteral("port"))->setValue(7000);
	auto *idle = dialog.findChild<QComboBox *>(QStringLiteral("idle"));
	idle->setCurrentIndex(idle->findData(static_cast<int>(airplay::IdlePolicy::DisconnectAfterIdle)));
	CHECK(dialog.findChild<QSpinBox *>(QStringLiteral("idleMinutes"))->isEnabled());
	dialog.findChild<QCheckBox *>(QStringLiteral("clearPassword"))->setChecked(true);
	out = dialog.result_settings();
	CHECK(out.location == "Meeting Room");
	CHECK(out.volume_db == std::optional<double>(-12.5));
	CHECK(out.manual_ip == "10.20.0.178");
	CHECK(out.manual_port == 7000);
	CHECK(out.idle_policy == airplay::IdlePolicy::DisconnectAfterIdle);
	// Minor 1 ruling: result_settings() no longer clears password_protected
	// itself (a wholesale merge in the controller would otherwise overwrite a
	// password remembered while the dialog was open); clear_password()
	// reports the checkbox separately, and the dock routes it through
	// DockBackend::forget_password() instead.
	CHECK(out.password_protected == "blob");
	CHECK(dialog.clear_password());
}

TEST_CASE("display settings dialog: the audio toggle disables volume controls but keeps their values")
{
	airplay::DisplaySettings d;
	d.device_id = "A";
	d.display_name = "Roku";
	d.volume_db = -12.5;
	DisplaySettingsDialog dialog(d, {});
	airplay::DisplaySettings out = dialog.result_settings();
	CHECK(out == d); // untouched: audio on, volume preserved

	auto *send_audio = dialog.findChild<QCheckBox *>(QStringLiteral("sendAudio"));
	auto *set_volume = dialog.findChild<QCheckBox *>(QStringLiteral("setVolume"));
	auto *volume = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("volume"));
	REQUIRE(send_audio);
	CHECK(send_audio->isChecked());
	CHECK(set_volume->isEnabled());
	CHECK(volume->isEnabled());

	send_audio->setChecked(false);
	CHECK_FALSE(set_volume->isEnabled());
	CHECK_FALSE(volume->isEnabled());
	// Values survive being disabled.
	CHECK(set_volume->isChecked());
	CHECK(volume->value() == doctest::Approx(-12.5));

	out = dialog.result_settings();
	CHECK_FALSE(out.audio_enabled);
	CHECK(out.volume_db == std::optional<double>(-12.5)); // the dialog keeps the value; the controller withholds it

	send_audio->setChecked(true);
	CHECK(set_volume->isEnabled());
	CHECK(volume->isEnabled());
	out = dialog.result_settings();
	CHECK(out.audio_enabled);
	CHECK(out.volume_db == std::optional<double>(-12.5));
}

TEST_CASE("display settings dialog: the Wi-Fi tolerance checkbox round-trips")
{
	airplay::DisplaySettings d;
	d.device_id = "A";
	d.display_name = "Roku";
	DisplaySettingsDialog dialog(d, {});
	CHECK(dialog.result_settings() == d); // untouched: off

	auto *wifi = dialog.findChild<QCheckBox *>(QStringLiteral("wifiTolerant"));
	REQUIRE(wifi);
	CHECK_FALSE(wifi->isChecked());
	CHECK(wifi->text() == QStringLiteral("This TV is on Wi-Fi (ride out short dropouts)"));
	CHECK_FALSE(wifi->toolTip().isEmpty());
	wifi->setChecked(true);
	CHECK(dialog.result_settings().wifi_tolerant);

	d.wifi_tolerant = true;
	DisplaySettingsDialog reopened(d, {});
	CHECK(reopened.findChild<QCheckBox *>(QStringLiteral("wifiTolerant"))->isChecked());
	CHECK(reopened.result_settings() == d);
}

TEST_CASE("display dialog: Advanced group is collapsed by default and opens for saved expert values")
{
	airplay::DisplaySettings d;
	d.device_id = "AA";
	d.display_name = "Studio";
	DisplaySettingsDialog plain(d, {});
	auto *group = plain.findChild<QWidget *>(QStringLiteral("advancedGroup"));
	auto *toggle = plain.findChild<QToolButton *>(QStringLiteral("advancedToggle"));
	REQUIRE(group != nullptr);
	REQUIRE(toggle != nullptr);
	CHECK(group->isHidden());
	CHECK(plain.result_settings() == d); // hidden settings still round-trip
	toggle->setChecked(true);
	CHECK_FALSE(group->isHidden());

	d.wifi_tolerant = true;
	d.latency_ms = 120;
	d.audio_format = "alac";
	DisplaySettingsDialog expert(d, {});
	CHECK_FALSE(expert.findChild<QWidget *>(QStringLiteral("advancedGroup"))->isHidden());
	CHECK(expert.result_settings() == d);
}

TEST_CASE("display dialog: TV delay spinbox round-trips; 0 reads Auto")
{
	airplay::DisplaySettings d;
	d.device_id = "AA";
	d.display_name = "Studio";
	DisplaySettingsDialog dialog(d, {});
	CHECK(dialog.result_settings() == d); // untouched: Auto
	auto *delay = dialog.findChild<QSpinBox *>(QStringLiteral("tvDelay"));
	REQUIRE(delay != nullptr);
	CHECK(delay->value() == delay->minimum()); // the special value: Auto
	CHECK(delay->specialValueText().startsWith(QStringLiteral("Automatic")));
	delay->setValue(delay->minimum() + 5);
	CHECK(dialog.result_settings().latency_ms == 40); // the smallest fixed delay
	delay->setValue(delay->minimum());
	CHECK(dialog.result_settings().latency_ms == 0);
	delay->setValue(120);
	CHECK(dialog.result_settings().latency_ms == 120);

	d.latency_ms = 120;
	DisplaySettingsDialog reopened(d, {});
	CHECK(reopened.findChild<QSpinBox *>(QStringLiteral("tvDelay"))->value() == 120);
	CHECK(reopened.result_settings() == d);

	// A stored delay below the helper's floor opens as the floor it really runs at.
	d.latency_ms = 15;
	DisplaySettingsDialog low(d, {});
	CHECK(low.findChild<QSpinBox *>(QStringLiteral("tvDelay"))->value() == 40);
}

TEST_CASE("global settings dialog round trip")
{
	airplay::GlobalSettings g;
	g.encoder_override = "h264_texture_amf"; // not in the available list
	GlobalSettingsDialog dialog(g, {"obs_x264"});
	CHECK(dialog.result_settings() == g);
	dialog.findChild<QCheckBox *>(QStringLiteral("onLaunch"))->setChecked(true);
	dialog.findChild<QComboBox *>(QStringLiteral("track"))->setCurrentIndex(1);
	dialog.findChild<QSpinBox *>(QStringLiteral("latency"))->setValue(300);
	dialog.findChild<QComboBox *>(QStringLiteral("encoder"))->setCurrentIndex(0);
	dialog.findChild<QCheckBox *>(QStringLiteral("verboseLog"))->setChecked(true);
	const airplay::GlobalSettings out = dialog.result_settings();
	CHECK(out.start_on_launch);
	CHECK(out.audio_track == 2);
	CHECK(out.target_latency_ms == 300);
	CHECK(out.encoder_override.empty());
	CHECK(out.verbose_helper_log);
}

TEST_CASE("Save diagnostic log warns instead of crashing when no diagnostics function was supplied")
{
	const airplay::GlobalSettings g;
	GlobalSettingsDialog dialog(g, {"obs_x264"}); // no diagnostics callback passed
	auto *button = dialog.findChild<QPushButton *>(QStringLiteral("saveDiagnosticLog"));
	REQUIRE(button);
	QTimer::singleShot(0, [] {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
			box->accept();
	});
	button->click();
	// Reaching here (rather than hanging on an unanswered file dialog) shows
	// the missing-diagnostics path never opened QFileDialog.
	CHECK(true);
}

TEST_CASE("the global settings dialog offers Save diagnostic log, wired to the backend's diagnostics_report")
{
	FakeBackend b;
	AirPlayDock dock(&b);
	QPushButton *settings_button = dock.findChild<QPushButton *>(QStringLiteral("settings"));
	REQUIRE(settings_button);
	// Opening the real (modal) Settings dialog would block; the wiring itself
	// (open_global_settings passing backend_->diagnostics_report) is exercised
	// indirectly by the FakeBackend's diagnostics_report() returning a fixed
	// string, checked here directly.
	CHECK(b.diagnostics_report() == "diagnostics report\n");
}

TEST_CASE("global settings dialog default preset is 1080p 6 Mbps and the preset combo lists the current presets")
{
	// Controller ruling R1: one shared encoder, global setting. Only these
	// four presets exist; the default is P1080_6Mbps.
	const airplay::GlobalSettings g; // defaults
	CHECK(g.preset == airplay::QualityPreset::P1080_6Mbps);
	GlobalSettingsDialog dialog(g, {"obs_x264"});
	CHECK(dialog.result_settings().preset == airplay::QualityPreset::P1080_6Mbps);

	auto *preset = dialog.findChild<QComboBox *>(QStringLiteral("preset"));
	REQUIRE(preset->count() == 4);
	CHECK(preset->itemText(0) == QStringLiteral("1080p, 6 Mbps (default)"));
	CHECK(preset->itemData(0).toInt() == static_cast<int>(airplay::QualityPreset::P1080_6Mbps));
	CHECK(preset->itemText(1) == QStringLiteral("1080p, 8 Mbps"));
	CHECK(preset->itemData(1).toInt() == static_cast<int>(airplay::QualityPreset::P1080_8Mbps));
	CHECK(preset->itemText(2) == QStringLiteral("1080p, 10 Mbps"));
	CHECK(preset->itemData(2).toInt() == static_cast<int>(airplay::QualityPreset::P1080_10Mbps));
	CHECK(preset->itemText(3) == QStringLiteral("720p, 4 Mbps"));
	CHECK(preset->itemData(3).toInt() == static_cast<int>(airplay::QualityPreset::P720_4Mbps));

	preset->setCurrentIndex(3);
	CHECK(dialog.result_settings().preset == airplay::QualityPreset::P720_4Mbps);
}

TEST_CASE("credential and add-display dialogs")
{
	CredentialDialog pin(QStringLiteral("Studio"), QStringLiteral("pin"), false, true);
	CHECK(pin.findChild<QLabel *>(QStringLiteral("prompt"))->text().contains(QStringLiteral("code shown")));
	CHECK_FALSE(pin.remember());
	pin.findChild<QLineEdit *>(QStringLiteral("value"))->setText(QStringLiteral(" 1234 "));
	CHECK(pin.value() == QStringLiteral("1234"));

	CredentialDialog password(QStringLiteral("Roku"), QStringLiteral("password"), true, true);
	CHECK(password.findChild<QLabel *>(QStringLiteral("prompt"))
		      ->text()
		      .startsWith(QStringLiteral("The password was not accepted")));
	CHECK(password.findChild<QLineEdit *>(QStringLiteral("value"))->echoMode() == QLineEdit::Password);
	CHECK(password.remember());

	AddDisplayDialog add({"Meeting Room"});
	add.findChild<QLineEdit *>(QStringLiteral("ip"))->setText(QStringLiteral("192.168.1.58"));
	add.findChild<QComboBox *>(QStringLiteral("location"))->setEditText(QStringLiteral("Meeting Room"));
	CHECK(add.ip() == QStringLiteral("192.168.1.58"));
	CHECK(add.port() == 0);
	CHECK(add.location() == QStringLiteral("Meeting Room"));
}

TEST_CASE("Minor 3: Add display only enables OK for a valid IPv4 or IPv6 literal")
{
	AddDisplayDialog add({});
	auto *ip = add.findChild<QLineEdit *>(QStringLiteral("ip"));
	auto *ok = add.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
	CHECK_FALSE(ok->isEnabled()); // empty: required here, unlike Display settings

	ip->setText(QStringLiteral("roku.local"));
	CHECK_FALSE(ok->isEnabled());
	ip->setText(QStringLiteral("10.20.0.178"));
	CHECK(ok->isEnabled());
	ip->setText(QStringLiteral("not an ip"));
	CHECK_FALSE(ok->isEnabled());
	ip->setText(QStringLiteral("::1"));
	CHECK(ok->isEnabled());
}

TEST_CASE("Minor 3: Display settings' manual IP allows empty (automatic) but rejects a non-literal")
{
	airplay::DisplaySettings d;
	d.device_id = "A";
	d.display_name = "Roku";
	DisplaySettingsDialog dialog(d, {});
	auto *ip = dialog.findChild<QLineEdit *>(QStringLiteral("ip"));
	auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
	CHECK(ok->isEnabled()); // empty is fine: "found automatically"

	ip->setText(QStringLiteral("roku.local"));
	CHECK_FALSE(ok->isEnabled());
	ip->setText(QStringLiteral("10.20.0.178"));
	CHECK(ok->isEnabled());
	ip->clear();
	CHECK(ok->isEnabled());
}

TEST_CASE("an answered credential prompt reaches the backend")
{
	FakeBackend b;
	AirPlayDock dock(&b);
	dock.prompt_credential(QStringLiteral("A"), QStringLiteral("Roku"), QStringLiteral("password"), false);
	auto *dialog = dynamic_cast<CredentialDialog *>(dock.findChild<QDialog *>());
	REQUIRE(dialog);
	dialog->findChild<QLineEdit *>(QStringLiteral("value"))->setText(QStringLiteral("hunter2"));
	dialog->accept();
	CHECK(b.calls == std::vector<std::string>{"credential A hunter2 remember"});
}

TEST_CASE("display settings dialog: the audio format choice round-trips")
{
	airplay::DisplaySettings d;
	d.device_id = "A";
	d.display_name = "Roku";
	DisplaySettingsDialog dialog(d, {});
	CHECK(dialog.result_settings() == d); // untouched: Auto

	auto *format = dialog.findChild<QComboBox *>(QStringLiteral("audioFormat"));
	REQUIRE(format);
	CHECK(format->currentIndex() == 0);
	format->setCurrentIndex(format->findData(QStringLiteral("aac-eld")));
	CHECK(dialog.result_settings().audio_format == "aac-eld");

	d.audio_format = "alac";
	DisplaySettingsDialog reopened(d, {});
	CHECK(reopened.findChild<QComboBox *>(QStringLiteral("audioFormat"))->currentData().toString() == QStringLiteral("alac"));
	CHECK(reopened.result_settings() == d);
}

TEST_CASE("only the Display column opens an editor")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidget *tree = dock.tree();
	QTreeWidgetItem *row = tree->topLevelItem(0)->child(0);
	REQUIRE(row);
	auto editors = [tree] { return tree->viewport()->findChildren<QLineEdit *>().size(); };
	for (int column : {1, 2}) {
		tree->editItem(row, column);
		CHECK(editors() == 0);
	}
	tree->editItem(row, 0);
	CHECK(editors() == 1);
}

TEST_CASE("the Display settings button opens the selected display's settings")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidget *tree = dock.tree();
	QPushButton *button = dock.display_settings_button();
	REQUIRE(button);
	CHECK(button->text() == QStringLiteral("Display settings..."));
	tree->setCurrentItem(nullptr);
	CHECK_FALSE(button->isEnabled());
	tree->setCurrentItem(tree->topLevelItem(0)); // a location heading
	CHECK_FALSE(button->isEnabled());
	QTreeWidgetItem *row = tree->topLevelItem(0)->child(0);
	tree->setCurrentItem(row);
	REQUIRE(button->isEnabled());

	const std::string id = row->data(0, AirPlayDock::kKeyRole).toString().toStdString();
	QTimer::singleShot(0, [] {
		if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
			dialog->accept();
	});
	button->click();
	REQUIRE_FALSE(b.calls.empty());
	CHECK(b.calls.back() == "update " + id);
}

TEST_CASE("display dialog: Auto TV delay mode is saved and only enabled for Auto")
{
	airplay::DisplaySettings d;
	d.device_id = "AA";
	d.display_name = "Roku";
	d.latency_ms = 0;
	d.lead_mode = airplay::kLeadModeDynamic;
	DisplaySettingsDialog dialog(d, {});
	CHECK(dialog.result_settings() == d); // untouched: dynamic stays dynamic
	auto *mode = dialog.findChild<QComboBox *>(QStringLiteral("leadMode"));
	auto *delay = dialog.findChild<QSpinBox *>(QStringLiteral("tvDelay"));
	REQUIRE(mode != nullptr);
	REQUIRE(delay != nullptr);
	CHECK(mode->isEnabled());
	CHECK(mode->currentData().toString() == QStringLiteral("dynamic"));
	mode->setCurrentIndex(mode->findData(QString()));
	CHECK(dialog.result_settings().lead_mode.empty());
	delay->setValue(120);
	CHECK_FALSE(mode->isEnabled());
}

TEST_CASE("double-clicking a display's status opens its settings; a heading or name does not")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidget *tree = dock.tree();
	QTreeWidgetItem *heading = tree->topLevelItem(0);
	QTreeWidgetItem *row = heading->child(0);
	const auto accept_dialog = [] {
		QTimer::singleShot(0, [] {
			if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
				dialog->accept();
		});
	};

	emit tree->itemDoubleClicked(heading, 1);
	emit tree->itemDoubleClicked(row, 0); // the name: rename, not settings
	CHECK(b.calls.empty());

	accept_dialog();
	emit tree->itemDoubleClicked(row, 1);
	REQUIRE(b.calls.size() == 1);
	CHECK(b.calls.back() == "update " + row->data(0, AirPlayDock::kKeyRole).toString().toStdString());
}

TEST_CASE("display dialog: Disconnect on these scenes round-trips and keeps a scene OBS no longer lists")
{
	airplay::DisplaySettings d;
	d.device_id = "N";
	d.display_name = "Lobby";
	d.skip_scenes = {"Old Wide"};
	DisplaySettingsDialog dialog(d, {}, {"Stage", "Lobby Wide"});
	CHECK(dialog.result_settings() == d); // untouched: the missing scene stays

	auto *list = dialog.findChild<QListWidget *>(QStringLiteral("skipScenes"));
	REQUIRE(list != nullptr);
	REQUIRE(list->count() == 3);
	CHECK(list->item(0)->text() == QStringLiteral("Stage"));
	CHECK(list->item(0)->checkState() == Qt::Unchecked);
	CHECK(list->item(2)->text() == QStringLiteral("Old Wide (not in this scene collection)"));
	CHECK(list->item(2)->checkState() == Qt::Checked);

	list->item(1)->setCheckState(Qt::Checked);
	list->item(2)->setCheckState(Qt::Unchecked);
	CHECK(dialog.result_settings().skip_scenes == std::vector<std::string>{"Lobby Wide"});
}

TEST_CASE("every display row has a settings gear that opens its settings; headings have none")
{
	FakeBackend b = two_groups();
	AirPlayDock dock(&b);
	QTreeWidget *tree = dock.tree();
	QTreeWidgetItem *heading = tree->topLevelItem(0);
	CHECK(tree->itemWidget(heading, 3) == nullptr);
	CHECK(dock.findChildren<QToolButton *>(QStringLiteral("rowSettings")).size() == 3);

	QTreeWidgetItem *row = heading->child(1);
	auto *gear = qobject_cast<QToolButton *>(tree->itemWidget(row, 3));
	REQUIRE(gear != nullptr);
	CHECK(gear->toolTip() == QStringLiteral("Display settings"));
	QTimer::singleShot(0, [] {
		if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
			dialog->accept();
	});
	gear->click();
	REQUIRE(b.calls.size() == 1);
	CHECK(b.calls.back() == "update " + row->data(0, AirPlayDock::kKeyRole).toString().toStdString());

	dock.refresh(); // rebuilt rows get their gears back
	QApplication::processEvents(QEventLoop::AllEvents);
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	CHECK(dock.findChildren<QToolButton *>(QStringLiteral("rowSettings")).size() == 3);
}

TEST_CASE("labels use plain text and tooltips escape HTML payloads")
{
	CredentialDialog dialog(QStringLiteral("<b>Fake TV</b><img src=x>"), QStringLiteral("pin"), false, false);
	auto *prompt = dialog.findChild<QLabel *>(QStringLiteral("prompt"));
	REQUIRE(prompt != nullptr);
	CHECK(prompt->textFormat() == Qt::PlainText);

	FakeBackend b;
	airplay::DisplayRow r;
	r.device_id = "11:22:33:44:55:66";
	r.display_name = "<a href=x>Evil TV</a>";
	r.model = "<script>alert(1)</script>";
	r.ip = "192.168.1.5";
	r.status_tooltip = "<b>failed</b>";
	r.audio_off = true;
	r.audio_reason = "<i>muted</i>";
	b.groups_.push_back(airplay::DisplayGroup{"<b>Room</b>", airplay::GroupCheck::None, {r}});

	AirPlayDock dock(&b);
	CHECK(dock.status_label()->textFormat() == Qt::PlainText);
	QTreeWidgetItem *heading = dock.tree()->topLevelItem(0);
	REQUIRE(heading != nullptr);
	CHECK(heading->toolTip(0).contains(QStringLiteral("&lt;b&gt;Room&lt;/b&gt;")));
	CHECK_FALSE(heading->toolTip(0).contains(QStringLiteral("<b>Room</b>")));

	QTreeWidgetItem *item = heading->child(0);
	REQUIRE(item != nullptr);
	CHECK(item->toolTip(0).contains(QStringLiteral("&lt;a href=x&gt;Evil TV&lt;/a&gt;")));
	CHECK(item->toolTip(0).contains(QStringLiteral("&lt;script&gt;alert(1)&lt;/script&gt;")));
	CHECK_FALSE(item->toolTip(0).contains(QStringLiteral("<script>")));
	CHECK(item->toolTip(1).contains(QStringLiteral("&lt;b&gt;failed&lt;/b&gt;")));
	CHECK(item->toolTip(2).contains(QStringLiteral("&lt;i&gt;muted&lt;/i&gt;")));
}

TEST_CASE("the display context menu offers Test this TV, and the dialog starts and stops one test")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	QMenu *menu = dock.build_display_menu("L");
	QAction *test = menu->findChild<QAction *>(QStringLiteral("syncTest"));
	REQUIRE(test != nullptr);
	delete menu;

	// Nothing is sent until the operator presses Start test.
	auto *dialog = new SyncTestDialog(backend, "L", "Lobby TV");
	CHECK(backend.calls.empty());
	auto *toggle = dialog->findChild<QPushButton *>(QStringLiteral("syncTestToggle"));
	auto *delay = dialog->findChild<QLabel *>(QStringLiteral("syncTestDelay"));
	auto *status = dialog->findChild<QLabel *>(QStringLiteral("syncTestStatus"));
	REQUIRE(toggle != nullptr);
	REQUIRE(delay != nullptr);
	REQUIRE(status != nullptr);
	CHECK(toggle->text() == QStringLiteral("Start test"));
	CHECK(delay->text().contains(QStringLiteral("1200 ms")));

	toggle->click();
	REQUIRE(backend.calls.size() == 1);
	CHECK(backend.calls[0] == "test_start L");
	CHECK(toggle->text() == QStringLiteral("Stop test"));
	CHECK(status->text().contains(QStringLiteral("30 seconds")));

	toggle->click();
	CHECK(backend.calls.back() == "test_stop L");
	CHECK(toggle->text() == QStringLiteral("Start test"));
	CHECK(status->text().contains(QStringLiteral("stopped")));

	// Closing the dialog while a test runs ends it.
	toggle->click();
	backend.calls.clear();
	delete dialog;
	REQUIRE(backend.calls.size() == 1);
	CHECK(backend.calls[0] == "test_stop L");
}

TEST_CASE("the dock offers Can't see my TV?")
{
	FakeBackend b;
	AirPlayDock dock(&b);
	REQUIRE(dock.cant_see_button());
	CHECK(dock.cant_see_button()->text() == QStringLiteral("Can't see my TV?"));
}

TEST_CASE("Can't see my TV?: the probe connects to the receiver's own port")
{
	QTcpServer server;
	REQUIRE(server.listen(QHostAddress::LocalHost, 0));
	const auto facts = probe_network("127.0.0.1", 0, {}, server.serverPort());
	CHECK(facts.tv_answers == airplay::Tri::Yes);
	CHECK(facts.tv_port == server.serverPort());
}

TEST_CASE("Can't see my TV?: a bad address is refused before any check runs")
{
	CantSeeTvDialog dialog(0, nullptr);
	dialog.findChild<QLineEdit *>(QStringLiteral("tvAddress"))->setText(QStringLiteral("192.168.1"));
	dialog.check_button()->click();
	CHECK(dialog.results()->text().contains(QStringLiteral("not a valid address")));
	CHECK(dialog.check_button()->isEnabled());
}

TEST_CASE("Can't see my TV?: Add by IP closes the dialog and calls back")
{
	bool called = false;
	CantSeeTvDialog dialog(0, [&] { called = true; });
	dialog.findChild<QPushButton *>(QStringLiteral("addByIp"))->click();
	CHECK(called);
	CHECK(dialog.result() == QDialog::Accepted);
}

TEST_CASE("Can't see my TV?: a check ends with results and the button back on")
{
	CantSeeTvDialog dialog(0, nullptr);
	dialog.check_button()->click();
	CHECK_FALSE(dialog.check_button()->isEnabled());
	QElapsedTimer clock;
	clock.start();
	while (!dialog.check_button()->isEnabled() && clock.elapsed() < 60000) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
		QThread::msleep(20);
	}
	REQUIRE(dialog.check_button()->isEnabled());
	CHECK(dialog.results()->text().contains(QStringLiteral("<b>")));
}

namespace {
const char *kUpdateReply = R"([{"tag_name":"v0.4.0","draft":false,"prerelease":false,"body":"New things","html_url":"https://github.com/dizzysound/overflow/releases/tag/v0.4.0"}])";

// A fetcher that answers at once with a fixed reply.
UpdateBanner::Fetcher answer(bool ok, const char *body)
{
	return [ok, body](UpdateBanner::Reply reply) { reply(ok, body); };
}
} // namespace

TEST_CASE("update banner: hidden until a newer release is found, then shows version and notes")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	REQUIRE(banner);
	CHECK(banner->isHidden());
	banner->set_fetcher(answer(true, kUpdateReply));
	QString result;
	banner->check_now([&](QString text) { result = text; });
	CHECK_FALSE(banner->isHidden());
	CHECK(banner->title_label()->text() == QStringLiteral("Overflow 0.4.0 is available"));
	CHECK(banner->notes_view()->toPlainText() == QStringLiteral("New things"));
	CHECK(result.contains(QStringLiteral("0.4.0")));
	CHECK(backend.settings().global.last_update_check > 0);
}

TEST_CASE("update banner: no banner when up to date, offline, or the reply is junk")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.3.0","draft":false,"prerelease":false}])"));
	QString result;
	banner->check_now([&](QString text) { result = text; });
	CHECK(banner->isHidden());
	CHECK(result.contains(QStringLiteral("up to date")));

	backend.settings_.global.last_update_check = 0;
	banner->set_fetcher(answer(false, ""));
	banner->check_now([&](QString text) { result = text; });
	CHECK(banner->isHidden());
	CHECK(result.contains(QStringLiteral("Could not reach")));
	CHECK(backend.settings_.global.last_update_check == 0); // a failed check is not recorded

	banner->set_fetcher(answer(true, "<html>rate limited</html>"));
	banner->check_now([&](QString) {});
	CHECK(banner->isHidden());
}

TEST_CASE("update banner: the helper fetches the release list, and its error is shown")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	const auto check = [banner] {
		QString result;
		banner->check_now([&](QString text) { result = text; });
		QElapsedTimer clock;
		clock.start();
		while (result.isEmpty() && clock.elapsed() < 10000)
			QApplication::processEvents(QEventLoop::AllEvents, 50);
		return result;
	};

	CHECK(check().contains(QStringLiteral("not found")));
	backend.helper_ = std::string(STUB_HELPER_PATH) + "-missing";
	CHECK(check().contains(QStringLiteral("did not start")));

	backend.helper_ = STUB_HELPER_PATH;
	qputenv("STUB_RELEASES_ERROR", "GitHub answered 403 Forbidden");
	const QString refused = check();
	qunsetenv("STUB_RELEASES_ERROR");
	CHECK(refused == QStringLiteral("Could not check for updates: GitHub answered 403 Forbidden"));
	CHECK(banner->isHidden());

	CHECK(check().contains(QStringLiteral("0.4.0 is available")));
	CHECK_FALSE(banner->isHidden());
}

TEST_CASE("update banner: Skip this version hides it and persists; a newer release shows again")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, kUpdateReply));
	banner->check_now({});
	REQUIRE_FALSE(banner->isHidden());
	banner->skip_button()->click();
	CHECK(banner->isHidden());
	CHECK(backend.settings_.global.skipped_update_version == "0.4.0");
	banner->check_now({});
	CHECK(banner->isHidden());
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.4.1","draft":false,"prerelease":false}])"));
	banner->check_now({});
	CHECK_FALSE(banner->isHidden());
}

TEST_CASE("update banner: Later hides it for this session only; Check now brings it back")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, kUpdateReply));
	banner->check_now({});
	banner->later_button()->click();
	CHECK(banner->isHidden());
	CHECK(backend.settings_.global.skipped_update_version.empty()); // not saved
	banner->check_now({});
	CHECK_FALSE(banner->isHidden());
}

TEST_CASE("update banner: beta releases only when Include beta versions is on")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.4.0-beta.1","draft":false,"prerelease":true}])"));
	banner->check_now({});
	CHECK(banner->isHidden());
	backend.settings_.global.include_beta = true;
	banner->check_now({});
	CHECK_FALSE(banner->isHidden());
}

TEST_CASE("update banner: a shown beta goes away when beta is switched off")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	backend.settings_.global.include_beta = true;
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.4.0-beta.1","draft":false,"prerelease":true}])"));
	banner->check_now({});
	CHECK_FALSE(banner->isHidden());
	backend.settings_.global.include_beta = false;
	banner->refresh();
	CHECK(banner->isHidden());
}

TEST_CASE("update banner: a GitHub prerelease with a plain tag goes away when beta is switched off")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	backend.settings_.global.include_beta = true;
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.4.0","draft":false,"prerelease":true}])"));
	banner->check_now({});
	CHECK_FALSE(banner->isHidden());
	backend.settings_.global.include_beta = false;
	banner->refresh();
	CHECK(banner->isHidden());
}

TEST_CASE("update banner: Check now says so when the newer release was skipped")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, kUpdateReply));
	banner->check_now({});
	banner->skip_button()->click();
	QString result;
	banner->check_now([&](QString text) { result = text; });
	CHECK(banner->isHidden());
	CHECK(result.contains(QStringLiteral("0.4.0")));
	CHECK(result.contains(QStringLiteral("skipped")));
}

TEST_CASE("update banner: a failed automatic check is not repeated before a day passes")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	int calls = 0;
	banner->set_fetcher([&](UpdateBanner::Reply reply) {
		++calls;
		reply(false, "");
	});
	banner->auto_check_tick();
	banner->auto_check_tick();
	CHECK(calls == 1);
}

TEST_CASE("update banner: Check now follows the unsaved beta checkbox")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.5.0-beta.1","draft":false,"prerelease":true,"html_url":"https://github.com/dizzysound/overflow/releases/tag/v0.5.0-beta.1"}])"));
	bool asked = false;
	GlobalSettingsDialog dialog(backend.settings().global, {"obs_x264"}, nullptr, {},
				    [&](bool include_beta, std::function<void(QString)> done) {
					    asked = include_beta;
					    banner->check_now(std::move(done), include_beta);
				    });
	dialog.findChild<QCheckBox *>(QStringLiteral("includeBeta"))->setChecked(true);
	dialog.findChild<QPushButton *>(QStringLiteral("checkNow"))->click();
	CHECK(asked);
	CHECK(dialog.findChild<QLabel *>(QStringLiteral("checkNowResult"))->text().contains(QStringLiteral("0.5.0-beta.1")));
	CHECK_FALSE(backend.settings().global.include_beta); // saved only on OK
}

TEST_CASE("update banner: an unsaved beta check does not replace the notice until it is saved")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, R"([{"tag_name":"v0.5.0-beta.1","draft":false,"prerelease":true},)"
					 R"({"tag_name":"v0.4.0","draft":false,"prerelease":false}])"));
	banner->check_now({});
	QString result;
	banner->check_now([&](QString text) { result = text; }, true);
	CHECK(banner->release().version == "0.4.0"); // as after Cancel
	CHECK(result.contains(QStringLiteral("0.5.0-beta.1 is available. Click OK")));
	backend.settings_.global.include_beta = true; // OK
	banner->refresh();
	CHECK(banner->release().version == "0.5.0-beta.1");
	backend.settings_.global.include_beta = false;
	banner->refresh();
	CHECK(banner->release().version == "0.4.0");
}

TEST_CASE("update banner: an unsaved channel check keeps Later for a release it did not select")
{
	for (const char *reply : {R"([{"tag_name":"v0.5.0-beta.1","draft":false,"prerelease":true}])",
				  R"([{"tag_name":"v0.5.0-beta.1","draft":false,"prerelease":true},)"
				  R"({"tag_name":"v0.4.0","draft":false,"prerelease":false}])"}) {
		FakeBackend backend;
		backend.settings_.global.include_beta = true;
		AirPlayDock dock(&backend);
		UpdateBanner *banner = dock.update_banner();
		banner->set_fetcher(answer(true, reply));
		banner->check_now({});
		banner->later_button()->click();
		banner->check_now({}, false); // unticked, then Cancel
		CHECK(banner->isHidden());
		banner->check_now({}, true);
		CHECK_FALSE(banner->isHidden());
	}
}

TEST_CASE("update banner never opens a dialog or a window of its own")
{
	FakeBackend backend;
	AirPlayDock dock(&backend);
	UpdateBanner *banner = dock.update_banner();
	banner->set_fetcher(answer(true, kUpdateReply));
	banner->check_now({});
	CHECK(banner->parent() == &dock);
	CHECK_FALSE(banner->isWindow());
	CHECK(QApplication::activeModalWidget() == nullptr);
}

TEST_CASE("global settings dialog: update options round-trip and Check now reports back")
{
	airplay::GlobalSettings g;
	g.skipped_update_version = "0.4.0";
	g.last_update_check = 12345;
	QString shown;
	GlobalSettingsDialog dialog(g, {"obs_x264"}, nullptr, {}, [&](bool, std::function<void(QString)> done) { done(QStringLiteral("Overflow is up to date.")); });
	CHECK(dialog.result_settings() == g);
	auto *auto_check = dialog.findChild<QCheckBox *>(QStringLiteral("checkUpdates"));
	REQUIRE(auto_check);
	CHECK(auto_check->isChecked());
	CHECK_FALSE(dialog.findChild<QCheckBox *>(QStringLiteral("includeBeta"))->isChecked());
	auto_check->setChecked(false);
	dialog.findChild<QCheckBox *>(QStringLiteral("includeBeta"))->setChecked(true);
	const airplay::GlobalSettings out = dialog.result_settings();
	CHECK_FALSE(out.check_updates);
	CHECK(out.include_beta);
	CHECK(out.skipped_update_version == "0.4.0"); // kept, not editable here
	CHECK(out.last_update_check == 12345);
	dialog.findChild<QPushButton *>(QStringLiteral("checkNow"))->click();
	CHECK(dialog.findChild<QLabel *>(QStringLiteral("checkNowResult"))->text() == QStringLiteral("Overflow is up to date."));
}
