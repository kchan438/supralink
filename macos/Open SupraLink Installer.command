#!/bin/sh
# Opens SupraLink Installer for this Mac. uname -m names the folder:
# arm64 on Apple silicon, x86_64 on Intel.
cd "$(dirname "$0")" || exit 1
app="$(uname -m)/SupraLinkInstaller"
if [ ! -x "$app" ]; then
  echo "SupraLink Installer requires a Mac with Apple silicon or an Intel processor."
  exit 1
fi
echo "SupraLink Installer opens in your web browser. Keep this window open while you use it."
echo "When you are done, close the browser tab and press Control-C here."
exec "./$app"
