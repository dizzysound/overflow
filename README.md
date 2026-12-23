# Overflow

[![Latest release](https://img.shields.io/github/v/release/dizzysound/overflow)](https://github.com/dizzysound/overflow/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/dizzysound/overflow/total)](https://github.com/dizzysound/overflow/releases)
[![Build](https://img.shields.io/github/actions/workflow/status/dizzysound/overflow/plugin.yml?branch=main)](https://github.com/dizzysound/overflow/actions/workflows/plugin.yml)
[![License: GPL v3](https://img.shields.io/github/license/dizzysound/overflow)](LICENSE)
[![Platforms: macOS, Windows, Linux](https://img.shields.io/badge/platforms-macOS%20%7C%20Windows%20%7C%20Linux-blue)](#install)
[![OBS Studio 32.x](https://img.shields.io/badge/OBS%20Studio-32.x-302E31?logo=obsstudio&logoColor=white)](https://obsproject.com/)

**Send your OBS program output to the TVs in other rooms, several at once, over AirPlay.**

![One OBS PC sends its program to AirPlay TVs in an overflow room, a meeting room and a lobby](docs/images/overview.svg)

Overflow is an OBS Studio plugin for overflow rooms, lobbies, meeting rooms, and any
other place that needs to see and hear what's happening in the main room. It encodes the OBS program
(video and audio) once and plays it on Apple TVs, Roku TVs and other AirPlay receivers, all at the
same time. You need no capture cards, HDMI runs or second computer, and your live stream and
recording are not affected.

## Screenshots

<p>
  <img src="docs/images/dock.png" width="560" alt="The Overflow dock in OBS: displays grouped by room, each with a status light, and the TV delay for each live display">
</p>

The Overflow dock: displays grouped by room, a status light for each, and each live display's TV
delay and audio health. (Sample rooms.)

<p>
  <img src="docs/images/display-settings.png" width="300" alt="Display settings: name, location, reconnect, audio, volume, address, Wi-Fi tolerance, TV delay, audio format and idle behavior">
  <img src="docs/images/settings.png" width="360" alt="Overflow settings: auto-start with OBS, streaming or recording, audio track, video preset, encoder, latency and timing">
</p>

Per-display settings, and the plugin's settings.

<p>
  <img src="docs/images/dock-update.png" width="560" alt="The Overflow dock with an update notice at the top: Overflow 0.4.0 is available, with What's new, Download, Skip this version and Later, and the release notes open below">
</p>

The update notice. (Sample version.)

## Features

- **Many rooms at once.** Check the displays you want and press Start. Group displays by location
  and switch a whole room on or off with one checkbox.
- **Apple TV and Roku.** AirPlay 2 with pairing (the on-screen code is asked for once and
  remembered), plus legacy AirPlay receivers.
- **Lip sync per room.** Each display has its own TV delay. In Auto mode the plugin raises the delay
  when late video, late audio or network loss repeats.
- **Its own encoder.** A dedicated H.264 encoder (NVENC, then AMD AMF, then Intel Quick Sync, then
  x264), separate from your stream and recording settings.
- **Hands-off operation.** Start automatically with OBS, with streaming or with recording.
  Reconnects on its own when a TV or the network drops out, and has a per-display restart for a TV
  woken from standby.
- **Hotkeys and remote control.** Blank, restore, start, stop and per-display on/off as OBS hotkeys
  and as obs-websocket requests, for a Stream Deck or Companion (see
  [Remote control](#remote-control)).
- **Crash isolation.** AirPlay runs in a separate helper process. If it fails, OBS keeps running and
  the plugin restarts the helper.
- **Network friendly.** Media is DSCP-marked (EF for audio, AF41 for video) so switches and Wi-Fi
  access points can prioritize it, and Wi-Fi-tolerant buffering can be turned on per display.

## Remote control

Every action is an OBS hotkey (Settings > Hotkeys, search "Overflow") and an obs-websocket vendor
request. Both run the same code. The vendor name is `overflow`. Needs obs-websocket 5 (built into
OBS 28 and later).

| Hotkey | Request type | Request data |
|---|---|---|
| Overflow: blank all | `blank` | none |
| Overflow: restore | `restore` | none |
| Overflow: blank / restore (toggle) | `toggle_blank` | none |
| Overflow: start all | `start` | none |
| Overflow: stop all | `stop` | none |
| Overflow: turn on / turn off *display* (one pair per saved display) | `display_on`, `display_off` | `{"display": "<name or device id>"}` |
| none | `location_on`, `location_off` | `{"location": "<location>"}` |
| none | `status` | none (read only) |

Every request answers `success` (true or false), `error` (when false), `running`, `blanked` and
`displays` (each with `id`, `name`, `location`, `enabled` and `state`). A request that fails changes
nothing and still answers with the current state. A request that changes something answers `accepted`
at once; read `status` for the result, which the dock also shows. A display name that two displays share is refused; use the device id.

**What Blank does.** The helper has no pause command, so Blank stops sending to every TV, the same
as Stop. A display set to stay connected, or still inside its idle timeout, keeps its connection;
the other sessions end. Restore starts again and the TVs reconnect with their saved pairing, which
takes the usual connect time. Restore starts Overflow only if Blank stopped it, so a Restore after a manual Stop
does nothing. Start and Stop forget a pending Restore.

**Stream Deck.** Use a "Hotkey" action bound to the Overflow hotkey, or any tool that can send the
obs-websocket `CallVendorRequest` request (Companion's OBS module has a vendor request action; its
exact name depends on the version). Use vendor name `overflow`, request type `blank`, request data `{}`. For one room, use
type `display_off` with `{"display": "Lobby"}`.

## Supported receivers

| Receiver | Status |
|---|---|
| Apple TV HD (AirPlay 2) | Tested |
| Apple TV 4K (3rd generation; AAC-ELD audio) | Tested (from macOS) |
| Roku TVs with AirPlay (tested: Hisense Roku TV) | Tested |
| UxPlay-based receivers, including interactive panels with an AirPlay receiver app | Tested |
| Other AirPlay 2 TVs (Samsung, LG, Vizio, Sony) | Untested; reports welcome |

Some receivers accept only AAC-ELD audio; Overflow includes an AAC-ELD encoder for them.
[Report how your receiver behaves](../../issues/new?template=receiver_report.yml).

## How it compares

Overflow is one of several ways to show the main room elsewhere. See
[docs/comparison.md](docs/comparison.md) for a sourced comparison of delay, cost, cabling, audio sync
and setup effort against YouTube on the TVs, HDMI, NDI, HDMI over IP, Resi and coax modulators.

## Requirements

- OBS Studio 32.x on one of:
  - Windows 10 or 11, 64-bit.
  - macOS 13 or later, Apple silicon or Intel.
  - Linux x86_64 (built on Ubuntu 24.04 against OBS from the OBS PPA; tests pass and it loads in
    OBS; one receiver session delivered picture and sound, on a low-power host with a reduced
    frame rate).
- The computer and the receivers on the same network, or receivers added by IP address.

The Windows build is in production use. The macOS and Linux builds are newer;
[`plugin/README.md`](plugin/README.md) says what has been tested on each.

## Install

Download the file for your system from [Releases](../../releases), close OBS, then:

- **Windows:** run `obs-overflow-<version>-windows-x64-setup.exe`. It finds OBS (standard or
  portable), installs the plugin, and adds a Windows Firewall rule for UDP 60000-60099 to the
  helper. The installer is not code-signed yet, so SmartScreen may say "Windows protected your PC":
  click **More info**, then **Run anyway**. The zip is still there if you prefer to install by
  hand; see [`plugin/README.md`](plugin/README.md#windows). Releases up to 0.3.0 have only the zip.
- **macOS:** unzip `obs-overflow-<version>-macos-universal.zip` (signed with a Developer ID and
  notarized by Apple, so macOS opens it without a warning) and move `obs-overflow.plugin` into
  `~/Library/Application Support/obs-studio/plugins/`. The `.pkg` installs to the same folder but is
  not signed, so macOS blocks it the first time: open **System Settings > Privacy & Security** and
  click **Open Anyway**.
- **Linux:** extract `obs-overflow-<version>-linux-x86_64.tar.gz` into
  `~/.config/obs-studio/plugins/` (for the OBS Flatpak,
  `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins/`).

To check a download, get `SHA256SUMS` from the same release and compare (macOS:
`shasum -a 256 -c SHA256SUMS --ignore-missing`; Linux: `sha256sum -c --ignore-missing SHA256SUMS`;
Windows: `Get-FileHash <file>` and compare with the line in `SHA256SUMS`).

New to Overflow? The [volunteer guide](docs/volunteer-guide.md) takes you from install to a running
room in about 10 minutes and has a Sunday-morning checklist. Start OBS and open **Docks > Overflow**.
Full instructions, upgrade steps and troubleshooting are in
[`plugin/README.md`](plugin/README.md).

## Update notice and privacy

Overflow tells you inside OBS when a new version is out. At OBS start, and then at most once a day,
it reads the public list of Overflow releases on GitHub (`api.github.com`, over HTTPS, no account
and no token). If a newer release exists, a notice shows at the top of the Overflow dock with
**What's new**, **Download** (opens the release page in your browser), **Skip this version** and
**Later**. The notice is only in the dock: it never opens a dialog, so it cannot pop up while you
stream or record. Overflow does not download or install anything by itself.

Overflow sends nothing but that one request. It sends no identifier, no version of your system, and
no list of your displays. GitHub sees the request as it sees any web request (your IP address).
Turn it off in **Settings > Advanced > Check for updates automatically**. **Check now** runs a check
on demand, and **Include beta versions** adds pre-releases (off by default).

## How it works

```
OBS program ──► obs-overflow (OBS plugin) ──pipes──► overflow-helper ──AirPlay──► Apple TV
                 dock, settings, H.264 encoder         one session per display   ──► Roku TV
                                                                                  ──► ...
```

The plugin (C++) encodes the program and supervises `overflow-helper` (Go), which runs one AirPlay
session per display. The two talk over the helper's stdin and stdout; see
[`docs/protocol.md`](docs/protocol.md).

## Repository layout

- `plugin/`: the OBS plugin, `obs-overflow`. Its logic lives in `plugin/core/` and builds and
  tests without OBS.
- `helper/`: `overflow-helper`, built from a fork of
  [omarroth/doubletake](https://github.com/omarroth/doubletake) (LGPL-3.0), vendored as a git
  subtree. Pull upstream fixes with
  `git subtree pull --prefix=helper https://github.com/omarroth/doubletake.git main --squash`.
- `eld-encoder/`: the AAC-ELD audio encoder for receivers that need it.
- `docs/protocol.md`: the wire protocol between the plugin and the helper.

## Contributing

Bug reports, receiver compatibility reports and pull requests are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md). Report security issues privately, as described in
[SECURITY.md](SECURITY.md).

## Use of AI tools

Most of Overflow's own code, tests and documentation were written with Claude Code, Anthropic's AI
coding tool, working from my requirements and design decisions. Automated tests cover the plugin
logic and the helper, and the Windows builds in production use were tested on real receivers. The
AirPlay sender it builds on, doubletake, is a separate upstream project and isn't covered by this
note. Please judge the code on its merits, and report problems through the issue forms.

## License and credits

GPLv3 (see `LICENSE`). Code under `helper/` is LGPL-3.0 (see `helper/LICENSE`). `eld-encoder` links
the Fraunhofer FDK AAC library and ships under its license (see `eld-encoder/LICENSE-NOTICE.md`).

`plugin/src/third_party/obs-websocket-api.h` is from [obs-websocket](https://github.com/obsproject/obs-websocket) (GPL-2.0-or-later).

The AirPlay sender is built on [doubletake](https://github.com/omarroth/doubletake) by Omar Roth.

AirPlay, Apple TV and Apple are trademarks of Apple Inc. Roku is a trademark of Roku, Inc. Overflow
is not affiliated with or endorsed by either company.
