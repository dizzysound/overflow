# Contributing to Overflow

Thanks for helping. Bug reports, receiver compatibility reports and pull requests are all welcome.

## Reporting a problem

Open an issue with the **Bug report** form. The most useful things to attach are:

- The diagnostic report: **Tools > Overflow: Save Diagnostic Log...** (secrets are redacted).
- The OBS log (**Help > Log Files**), cut to the lines starting with `[obs-overflow]`.
- The receiver's make and model, and how it is connected (Ethernet or Wi-Fi).

If a receiver works, half works or doesn't work at all, the **Receiver report** form helps other
people find out before they buy hardware.

## Building and testing

The plugin logic in `plugin/core/` builds and tests without OBS or Qt:

```bash
cmake -S plugin/tests -B plugin/build-tests
cmake --build plugin/build-tests
ctest --test-dir plugin/build-tests --output-on-failure
```

The helper is a Go module:

```bash
cd helper
go vet ./...
go test ./...
make helper            # bin/overflow-helper and bin/airplay-feed
make helper-windows    # Windows cross-build
```

The full plugin builds against OBS 32.2.2 in GitHub Actions (`.github/workflows/plugin.yml`). On a
Mac, `plugin/tools/build-windows-local.sh` cross-builds the Windows package with clang-cl.

`helper/cmd/airplay-feed` drives the helper with a built-in test clip and tone, which is the
quickest way to test against a receiver without OBS.

### Signed macOS release

CI builds the macOS package ad hoc signed. A release that opens without the Gatekeeper warning is
built on a Mac with `plugin/tools/package-macos.sh` and these environment variables:

```bash
CODESIGN_IDENT="Developer ID Application: Name (TEAMID)" \
INSTALLER_IDENT="Developer ID Installer: Name (TEAMID)" \
NOTARY_PROFILE="your-notary-profile" \
plugin/tools/package-macos.sh
```

`CODESIGN_IDENT` signs the plugin and its helper programs with the hardened runtime and a secure
timestamp. `INSTALLER_IDENT` signs the `.pkg`. `NOTARY_PROFILE` notarizes and staples the plugin
and the `.pkg`, then verifies the plugin signature and staple and runs `spctl` on the `.pkg`. Create the profile once with
`xcrun notarytool store-credentials`. Without `INSTALLER_IDENT` the `.pkg` stays unsigned and
unnotarized. Signing needs the login keychain unlocked, so run it in a Terminal on the Mac, not
over ssh. Keep the certificates and the notary credentials out of the repository and CI.

When the release is published, the `checksums` workflow adds `SHA256SUMS` for every asset. To run it
again for a tag, start it from the Actions tab with that tag.

## Pull requests

- Keep each pull request to one change, with tests for logic in `plugin/core/` or `helper/`.
- Run the core tests and `go test ./...` before opening it, and say in the description what you
  tested on real receivers, if anything.
- `helper/` is a subtree of [doubletake](https://github.com/omarroth/doubletake). Fixes to the
  AirPlay sender itself that aren't specific to Overflow are worth offering upstream too.
- Formatting: `.clang-format` for C++, `gofmt` for Go.

## Code layout

| Path | What |
|---|---|
| `plugin/src/` | OBS-facing code: module entry, output, controller, Qt dock and dialogs |
| `plugin/core/` | Logic without OBS or Qt: settings, protocol, supervisor, latency policy |
| `helper/cmd/overflow-helper/` | The helper's entry point |
| `helper/internal/airplay/` | AirPlay sessions, pairing, RTP, timing |
| `helper/internal/bridge/` | The plugin protocol inside the helper |
| `docs/protocol.md` | The plugin-to-helper protocol |

## License

By contributing you agree that your contribution is licensed under GPLv3, or LGPL-3.0 for code
under `helper/`.
