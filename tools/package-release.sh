#!/bin/sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=${1:?release version}
case "$VERSION" in ''|*[!0-9.]*) echo 'Invalid release version' >&2; exit 2;; esac
W=$(mktemp -d /private/tmp/gmbox-package.XXXXXX)
trap 'rm -rf "$W"' EXIT
NAME="GMBox-$VERSION-macOS-arm64"
STAGE="$W/$NAME"
APP="$STAGE/GMBox.app"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/Native"
cp "$ROOT/build/GMBox.app/Contents/Info.plist" "$APP/Contents/Info.plist"
cp "$ROOT/build/GMBox.app/Contents/MacOS/vmfc" "$APP/Contents/MacOS/vmfc"
cp "$ROOT/build/GMBox.app/Contents/MacOS/hvf_win" "$APP/Contents/MacOS/hvf_win"
for asset in edk2-aarch64-gmbox-pci2-boot-code.fd qemu-virt-nvme-gic3-flash.dtb acpi_tables.bin acpi_rsdp.bin acpi_loader.bin LICENSE.txt; do
  cp "$ROOT/build/GMBox.app/Contents/Resources/Native/$asset" "$APP/Contents/Resources/Native/$asset"
done
cp "$ROOT/README.md" "$ROOT/README.it.md" "$ROOT/LICENSE" "$ROOT/NOTICE" "$STAGE/"
cp "$ROOT/LICENSE" "$ROOT/NOTICE" "$APP/Contents/Resources/"
# Distribute the exact firmware used in the verified native boot.
EXPECTED=$(awk '/pci2-boot-code.fd$/ {print $1}' "$ROOT/tools/firmware/SHA256SUMS")
ACTUAL=$(shasum -a 256 "$APP/Contents/Resources/Native/edk2-aarch64-gmbox-pci2-boot-code.fd" | awk '{print $1}')
[ "$EXPECTED" = "$ACTUAL" ] || { echo 'Firmware checksum mismatch' >&2; exit 1; }
strip -x "$APP/Contents/MacOS/vmfc" "$APP/Contents/MacOS/hvf_win"
codesign --force --sign - --entitlements "$ROOT/tools/hvf.entitlements" "$APP/Contents/MacOS/hvf_win"
codesign --force --sign - --entitlements "$ROOT/resources/entitlements.plist" "$APP"
codesign --verify --deep --strict "$APP"
"$APP/Contents/MacOS/vmfc" runtime-check
"$APP/Contents/MacOS/vmfc" version | head -n 1
OUT="$ROOT/build/$NAME.zip"
ditto -c -k --sequesterRsrc --keepParent "$STAGE" "$OUT"
(cd "$ROOT/build" && shasum -a 256 "$NAME.zip" > "$NAME.zip.sha256")
printf 'Release archive: %s\n' "$OUT"
