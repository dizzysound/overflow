# Security policy

## Reporting a vulnerability

Please do not open a public issue. Report it privately through GitHub:
**Security > Report a vulnerability** on this repository. You'll get a reply within a week.

## What Overflow stores

- **Pairing keys and pinned receiver identities** for each receiver, written atomically with `0600` permissions in `credentials.json` inside the plugin's settings folder (or `~/.config/doubletake/credentials.json` for standalone `doubletake`):
  - Windows: `%APPDATA%\obs-studio\plugin_config\obs-overflow\credentials.json`
  - macOS: `~/Library/Application Support/obs-studio/plugin_config/obs-overflow/credentials.json`
  - Linux: `~/.config/obs-studio/plugin_config/obs-overflow/credentials.json`
- **Settings** (`settings.json`) in the same folder, written atomically with `0600` permissions on POSIX systems.
- **AirPlay passwords** you choose to save, stored in the OS secret store with an opaque reference in `settings.json`:
  - Windows: encrypted for the current Windows user with DPAPI.
  - macOS: stored in the Login Keychain with `kSecAttrAccessibleWhenUnlockedThisDeviceOnly` (non-syncable).
  - Linux: stored via Secret Service (`libsecret`).

The helper never logs key material, even with verbose logging, and the diagnostic report redacts
anything that looks like a secret. If you find a log line or report that leaks one, that's a
security bug.

## Network exposure

The helper accepts inbound UDP packets on ports 60000-60099 (timing and audio control), filtered
by the active receiver's IP address. Overflow is meant for a trusted local network; don't expose
those ports to the internet.
