#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Christopher Gillespie
#
# Builds the macOS universal package on a Mac with Xcode (OBS 32.2.2 needs the
# macOS 26.5 SDK or later), Go and CMake:
#
#   plugin/release/obs-overflow-<version>-macos-universal.pkg
#     installs obs-overflow.plugin into /Library/Application Support/obs-studio/plugins
#   plugin/release/obs-overflow-<version>-macos-universal.zip
#     the bare obs-overflow.plugin, for ~/Library/Application Support/obs-studio/plugins
#
# Default: ad-hoc signed, not notarized (what CI builds). Environment variables
# select a release build:
#   CODESIGN_IDENT   "Developer ID Application: ..." for the bundle and the helper
#                    programs inside it (hardened runtime, secure timestamp)
#   CODESIGN_TEAM    optional team ID
#   INSTALLER_IDENT  "Developer ID Installer: ..." signs the .pkg (productsign)
#   NOTARY_PROFILE   notarytool keychain profile; notarizes and staples the
#                    plugin bundle and the .pkg. Needs a Developer ID
#                    CODESIGN_IDENT; the .pkg is notarized only when it is signed.
# Signing and notarizing need the keychain unlocked (a Terminal session on the
# Mac, not ssh). See CONTRIBUTING.md, "Signed macOS release".
#
# SKIP_ELD=1 reuses an existing helper/bin/macos/eld-encoder (fdk-aac is slow).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLUGIN="$ROOT/plugin"
[ "$(uname -s)" = Darwin ] || { echo "run this on macOS" >&2; exit 1; }

VERSION="$(sed -n 's/^ *"version": *"\([0-9.]*\)",*$/\1/p' "$PLUGIN/buildspec.json" | tail -n 1)"
[ -n "$VERSION" ] || { echo "no version in buildspec.json" >&2; exit 1; }
export CODESIGN_IDENT="${CODESIGN_IDENT:--}"
INSTALLER_IDENT="${INSTALLER_IDENT:-}"
NOTARY_PROFILE="${NOTARY_PROFILE:-}"
if [ "$CODESIGN_IDENT" = - ]; then
	{ [ -z "$INSTALLER_IDENT" ] && [ -z "$NOTARY_PROFILE" ]; } || {
		echo "INSTALLER_IDENT and NOTARY_PROFILE need a Developer ID in CODESIGN_IDENT" >&2
		exit 1
	}
fi

make -C "$ROOT/helper" helper-macos
if [ "${SKIP_ELD:-}" != 1 ] || [ ! -x "$ROOT/helper/bin/macos/eld-encoder" ]; then
	"$ROOT/eld-encoder/build.sh" macos
fi

cd "$PLUGIN"
cmake --preset macos -DENABLE_CCACHE=OFF -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
	-DAIRPLAY_HELPER_BIN_DIR="$ROOT/helper/bin/macos"
cmake --build --preset macos
INSTALL="$PLUGIN/release/macos-install"
rm -rf "$INSTALL"
# The install script also runs pkgbuild/productbuild (cmake/macos/resources).
cmake --install build_macos --config RelWithDebInfo --prefix "$INSTALL"

BUNDLE="$INSTALL/obs-overflow.plugin"
expected=(
	Contents/MacOS/obs-overflow
	Contents/MacOS/overflow-helper
	Contents/MacOS/eld-encoder
	Contents/Resources/locale/en-US.ini
	Contents/Resources/LICENSE.txt
	Contents/Resources/README.txt
	Contents/Resources/licenses/nlohmann-json-MIT.txt
	Contents/Resources/licenses/doubletake-LGPL-3.0.txt
	Contents/Resources/licenses/eld-encoder-LICENSE-NOTICE.md
	Contents/Resources/licenses/eld-encoder-FDK-AAC-NOTICE.txt
)
for f in "${expected[@]}"; do
	[ -e "$BUNDLE/$f" ] || { echo "missing from the bundle: $f" >&2; exit 1; }
done
for f in obs-overflow overflow-helper eld-encoder; do
	archs="$(lipo -archs "$BUNDLE/Contents/MacOS/$f")"
	case "$archs" in
	"x86_64 arm64" | "arm64 x86_64") ;;
	*) echo "not universal: $f ($archs)" >&2; exit 1 ;;
	esac
done
codesign --verify --deep --strict "$BUNDLE"
if [ "$CODESIGN_IDENT" != - ]; then
	# Notarization needs the hardened runtime and a secure timestamp on every
	# Mach-O file, signed by the Developer ID.
	for f in obs-overflow overflow-helper eld-encoder; do
		info="$(codesign -dvv "$BUNDLE/Contents/MacOS/$f" 2>&1)"
		for want in "Authority=Developer ID Application" "Timestamp=" "(runtime)"; do
			case "$info" in
			*"$want"*) ;;
			*) echo "$f: signature lacks '$want'" >&2; exit 1 ;;
			esac
		done
	done
	info="$(codesign -dvv "$BUNDLE" 2>&1)"
	case "$info" in
	*"(runtime)"*"Timestamp="* | *"Timestamp="*"(runtime)"*) ;;
	*) echo "the bundle signature lacks the hardened runtime or a timestamp" >&2; exit 1 ;;
	esac
fi
[ -f "$INSTALL/obs-overflow.pkg" ] || { echo "the install step made no .pkg" >&2; exit 1; }

PKG="$PLUGIN/release/obs-overflow-$VERSION-macos-universal.pkg"
ZIP="$PLUGIN/release/obs-overflow-$VERSION-macos-universal.zip"
cp "$INSTALL/obs-overflow.pkg" "$PKG"
rm -f "$ZIP"

NOTARIZE_TMP=""
trap '[ -z "$NOTARIZE_TMP" ] || rm -rf "$NOTARIZE_TMP"' EXIT
notarize() { # notarize <file>: submit, wait, fail unless Accepted
	local out
	out="$(xcrun notarytool submit "$1" --keychain-profile "$NOTARY_PROFILE" --wait 2>&1)" || {
		echo "$out" >&2
		echo "notarization failed for $1 (log: xcrun notarytool log <id> --keychain-profile $NOTARY_PROFILE)" >&2
		exit 1
	}
	echo "$out"
	case "$out" in *"status: Accepted"*) ;; *) echo "not accepted: $1" >&2; exit 1 ;; esac
}

if [ -n "$INSTALLER_IDENT" ]; then
	productsign --sign "$INSTALLER_IDENT" --timestamp "$PKG" "$PKG.signed"
	mv "$PKG.signed" "$PKG"
	pkgutil --check-signature "$PKG"
elif [ "$CODESIGN_IDENT" != - ]; then
	echo "warning: INSTALLER_IDENT not set; the .pkg is not signed and not notarized" >&2
fi

if [ -n "$NOTARY_PROFILE" ]; then
	NOTARIZE_TMP="$(mktemp -d)"
	ditto -c -k --norsrc --noextattr --keepParent "$BUNDLE" "$NOTARIZE_TMP/obs-overflow.zip"
	notarize "$NOTARIZE_TMP/obs-overflow.zip"
	xcrun stapler staple "$BUNDLE"
	xcrun stapler validate "$BUNDLE"
	if [ -n "$INSTALLER_IDENT" ]; then
		notarize "$PKG"
		xcrun stapler staple "$PKG"
		xcrun stapler validate "$PKG"
	fi
fi
# Zip after stapling, so the ticket is inside the zip. --norsrc --noextattr keeps
# com.apple.provenance out of the zip as "._" entries (they break codesign --verify after unzip).
ditto -c -k --norsrc --noextattr --keepParent "$BUNDLE" "$ZIP"
pkgutil --payload-files "$PKG" | grep -E "obs-overflow.plugin/Contents/MacOS/" || {
	echo "the .pkg payload has no plugin binaries" >&2
	exit 1
}
echo "built $PKG"
echo "built $ZIP"
shasum -a 256 "$PKG" "$ZIP"
if [ -n "$NOTARY_PROFILE" ]; then
	codesign --verify --deep --strict --verbose=2 "$BUNDLE"
	xcrun stapler validate "$BUNDLE"
	if [ -n "$INSTALLER_IDENT" ]; then spctl -a -t install -vv "$PKG"; fi
fi
