# Changelog

All notable changes to Overflow. The format follows [Keep a Changelog](https://keepachangelog.com/),
and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.4.2] - 2026-12-26

Upgrade note: on Windows and macOS, 0.4.0 and 0.4.1 cannot see new versions (see Fixed), so install
this version by hand.

### Fixed

- The update check failed on Windows and macOS with "Could not reach GitHub". OBS does not ship the
  part of Qt that opens HTTPS addresses, so Overflow's own helper program now reads the release list.
  When a check fails, Settings now shows the reason.

## [0.4.1] - 2026-12-26

A maintenance release with no new features. Overflow's own code is the same as in 0.4.0.

### Changed

- Updated the Go libraries used for encryption and system calls (`golang.org/x/crypto` 0.62.0,
  `golang.org/x/sys` 0.51.0).

## [0.4.0] - 2026-12-23

Upgrade note: 0.3.0 has no update notice, so install this version by hand. Later versions show in the
dock.

### Added

- **Test this TV.** Right-click a display in the dock and choose "Test this TV..." to send that one
  display a color-bar picture that flashes white once a second, with a click at each flash, so a
  volunteer can check picture, sound and lip-sync before a service. The other displays keep the live
  stream. The dialog shows the TV delay Overflow is using for that display and where to change it.
  The test is off until you press Start test, and ends by itself after 30 seconds, when you press
  Stop test, or when you close the dialog. Not yet checked on a live receiver.
- OBS hotkeys and obs-websocket vendor requests (vendor `overflow`) for blank all, restore, start
  all, stop all, per-display on and off, per-location on and off, and a read-only status. See
  "Remote control" in the README.
- Each release gets a `SHA256SUMS` file covering every asset.
- A red banner in the dock names a display that stopped getting the stream and says why (in plain
  words for a refused or unanswered connection; the log keeps the full error), and a count shows how
  many selected displays are live. A display that CeilingGuard reconnects shows as a short amber
  "reconnecting" notice. Optional desktop notification (Settings, Advanced; off by default).
- "Can't see my TV?" in the dock. It reads the network and lists the likely causes with a one-line fix each: macOS Local Network access, the firewall rule for UDP 60000-60099, a Public network profile on Windows, no reply to the TV search, a VPN, a TV on another subnet, a typed TV address that does not answer (tried on the port the receiver is known to use, else 7000), and Wi-Fi client isolation. It changes no setting. The Windows checks and the Linux firewalld check have not been run on those systems yet.
- Windows installer (`obs-overflow-<version>-windows-x64-setup.exe`). It finds standard or portable
  OBS Studio, installs the plugin, adds a Windows Firewall rule for UDP 60000-60099 to the helper,
  and removes both on uninstall. Not code-signed yet. The zip stays available.
- Update notice in the Overflow dock. At OBS start, and then at most once a day, Overflow reads the public release list on GitHub. When a newer version exists, the dock shows "Overflow X.Y.Z is available" with What's new, Download, Skip this version and Later. It never opens a dialog and never installs anything. Settings > Advanced has Check for updates automatically (on), Include beta versions (off) and Check now. Nothing is sent except the plain GitHub request.

### Fixed

- On macOS, the check boxes in the dock and in the "Disconnect this TV during these scenes" list are
  visible again. The rows had a blank space where the box belongs.
- Pairing with a Mac that has "Require password" on. Overflow now asks for the code the Mac shows, and
  for the AirPlay password only if the Mac asks for it. It makes no attempt without the code first,
  because the Mac counts that as a wrong code and locks pairing. (Seen live on one Mac, model Mac14,2,
  which never asked for the password.)
- When a receiver asks for a wait before the next pairing attempt, Overflow waits that long.

### Changed

- The README install text says the macOS `.zip` is notarized and the `.pkg` is not signed.

## [0.3.0] - 2026-12-16

Upgrade note: a receiver paired with an earlier version may ask for its PIN again once after the
upgrade. Have someone at the receiver to enter it.

### Security

- Pairing now checks and saves the receiver's identity key, and rejects a receiver whose advertised
  key conflicts with a saved one. A saved pairing with no key forces a full PIN pairing instead of
  trusting the receiver silently.
- Stricter checks on pairing messages (SRP proof, zero values, empty error fields), discovery
  results (loopback, link-local, multicast addresses and invalid ports are ignored), RTSP
  responses and receiver-supplied ports. Timing replies are accepted only from the receiver.
- `credentials.json` and `settings.json` (macOS, Linux) are written atomically with owner-only
  permissions. Fallback sockets and lock files on macOS and Linux live in a private per-user
  directory. Saved macOS Keychain passwords stay on this device.
- Receiver names and statuses in the dock are shown as plain text. Session keys are no longer
  written to debug output, and the diagnostic report redacts more secrets.
- The KDE Plasma widget passes the PIN or password to `doubletake-ctl` on stdin. It can still
  appear briefly in the widget's own shell command and in the Plasma log.
- `eld-encoder` is built with compiler hardening flags. The plugin turns AAC-ELD off with the
  helper's new `-no-eld-encoder` option instead of a placeholder encoder path.

### Changed

- Less CPU and memory per frame in the audio, video and bridge paths (ALAC packing, encryption,
  Annex-B parsing, broadcast fan-out, bridge reads). The audio and video sent to the receiver are
  unchanged.

## [0.2.1] - 2026-10-08

### Fixed

- A TV delay raised by a ceiling reconnect now holds only until OBS closes, which is when OBS drops
  the audio buffering that caused it. It was kept as that display's starting delay for the next
  time, and Auto lowers a saved delay by only 10 ms a session, so a service that hit the ceiling
  once would have opened that display hundreds of milliseconds late for weeks afterwards.
  (Covered by a test; not yet seen in a live OBS reconnect.)

## [0.2.0] - 2026-10-04

### Added

- Apple VideoToolbox (hardware, macOS) and VAAPI (Linux) in the encoder fallback, ahead of x264.
- Per-display "Disconnect on these scenes": a display drops while a chosen scene is on program and
  reconnects on any other; streaming and recording are unaffected.
- A settings gear on each display's row in the dock (and a double-click on its status) opens its
  Display settings.
- macOS package: a universal (Apple silicon and Intel) `.pkg` installer and a `.zip` of
  `obs-overflow.plugin`, with `overflow-helper` and `eld-encoder` inside the bundle. Ad-hoc signed,
  not notarized. macOS 13 or later.
- Linux package: an x86_64 tarball in OBS's per-user plugin layout, built on Ubuntu 24.04 against
  OBS 32 from the OBS PPA.
- `eld-encoder` for macOS and Linux, so AAC-ELD-only receivers (Apple TV) get audio on every OS.
- Saved AirPlay passwords on macOS (login Keychain) and Linux (Secret Service: GNOME Keyring,
  KWallet, KeePassXC). Without a Secret Service on Linux the password is kept for the OBS session
  only, as before.

### Fixed

- When OBS adds audio buffering mid-session (seen on 2026-10-04: +362 ms for an NDI source) and an
  Auto display's TV delay can no longer reach what the audio needs, Overflow now says so in the
  dock and the OBS log, and after 30 s reconnects that display with a higher TV delay (at most
  three times per run, 5 and 20 minutes apart). Before, it dropped that display's audio as late for the rest of the session without a warning. A
  fixed TV delay gets the warning only.
- macOS: entering a pairing code no longer leaves an empty "Overflow" window behind (verified
  with a reproduction and a test; not yet re-run in OBS).
- The helper no longer uses a full CPU core when the computer has no network (Wi-Fi off, cable
  out); receiver discovery now waits 5 s between scans that end early.

## [0.1.0] - 2026-10-03

First release, Windows only.

### Added

- OBS plugin with the Overflow dock: displays grouped by location, master Start/Stop, per-display
  restart, reconnect, settings and pairing management, and a diagnostic report with secrets
  redacted.
- `overflow-helper`, an AirPlay sender (from doubletake) that runs one session per display: Apple TV
  (AirPlay 2, with pairing), Roku TVs, and legacy UxPlay-based receivers.
- Dedicated H.264 encoder with fallback NVENC, AMD AMF, Intel Quick Sync, x264.
- Per-display TV delay, with an Auto mode that raises it when late video, late audio or loss repeats.
- AAC-ELD audio through `eld-encoder` for receivers that require it.
- DSCP marking of media, and per-display Wi-Fi tolerance.
- Audio sample timeline: plugin audio is placed by sample position through a filtered clock mapping,
  which removed audible glitches on hardware receivers.

### Changed

- The project was renamed from obs-airplay to Overflow: the module is `obs-overflow` and the helper
  `overflow-helper`. Settings and pairings are copied from the old folder on first start.
