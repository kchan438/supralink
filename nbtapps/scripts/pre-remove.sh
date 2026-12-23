#!/bin/sh
# Runs before NBTApps removes SupraLink. The agent runs it for a removal only,
# not for an upgrade, so the settings below stay across updates.
#
# SupraLink keeps its settings in its own plugin folder (see
# native/supralink/app_identity.h). They are in no package record, so the
# agent would leave them, and with them the folder. gateway-ip.txt is the
# optional gateway address a user may put there.
[ "$NBT_ACTION" = remove ] || exit 0
folder=${NBT_VAR_PLUGINS_DIR:-/var/opt/hmi/data/ID5/Plugins}/SupraLink
[ -d "$folder" ] && [ ! -L "$folder" ] || exit 0
for name in tire-profile supralink.prefs warning-limits bar-colors value-display peak-markers shift-points \
    head-unit-stats free-notice gateway-ip.txt tuning-suite mg-flasher-profile tuning-preferences; do
    rm -f "$folder/$name" "$folder/$name.tmp"
done
exit 0
