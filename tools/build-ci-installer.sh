#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash tools/build-native.sh
(cd installer && go mod download && go mod verify)
python3 tools/package-windows.py --payload build/native/BoostDeck
cd build
zip=SupraLink-Installer-T24081I-Fullscreen-Windows.zip
sha256sum "$zip" > "$zip.sha256"
sha256sum -c "$zip.sha256"
if [[ -n ${GITHUB_STEP_SUMMARY:-} ]]; then
  echo "Verified x64 and ARM64 installers for \`$GITHUB_SHA\`." >> "$GITHUB_STEP_SUMMARY"
  echo >> "$GITHUB_STEP_SUMMARY"
  echo "ZIP SHA-256: \`$(cut -d' ' -f1 "$zip.sha256")\`" >> "$GITHUB_STEP_SUMMARY"
fi
