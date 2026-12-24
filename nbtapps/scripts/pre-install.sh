#!/bin/sh
# Runs before NBTApps installs or upgrades SupraLink (NBT_ACTION is install or
# upgrade). A non-zero exit stops the job before a file is placed, and the
# lines printed here are in the NBTApps install log.
#
# SupraLink installs on any NBT Evo iDrive 6 software, although it is tested on
# NBTevo_T24081I only. Like the Windows installer, this hook checks neither
# the software version nor the framework libraries. It refuses a display
# reported as other than 1280 x 480 and an older SupraLink in the BoostDeck
# plugin folder.
#
# SUPRALINK_TEST_ROOT is for tests/test_nbtapps_package.py only. The agent
# starts hooks with an environment of its own, so it is empty on a car.
root=${SUPRALINK_TEST_ROOT:-}
plugins=${NBT_VAR_PLUGINS_DIR:-/var/opt/hmi/data/ID5/Plugins}

refuse() {
    echo "SupraLink cannot be installed: $*"
    exit 1
}

# EntryNav2 can have the same display, but cannot load this QNX payload.
kernel=$(uname -s 2>/dev/null) || refuse "Could not identify the head unit operating system."
[ "$kernel" = QNX ] || refuse "This package requires NBT Evo on QNX. It cannot run on EntryNav2."

display=$(LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib "$root/opt/sys/bin/LayerManagerControl" get screen 0 2>/dev/null |
    sed -n 's/.*[Rr]esolution: *x *= *\([0-9][0-9]*\), *y *= *\([0-9][0-9]*\).*/\1x\2/p')
case "$display" in
    1280x480) ;;
    "") echo "SupraLink: the display size could not be read. SupraLink is laid out for 1280 x 480." ;;
    *) refuse "SupraLink is laid out for a 1280 x 480 display, and this head unit reports ${display%x*} x ${display#*x}." ;;
esac

# Earlier SupraLink Windows installers put SupraLink into BoostDeck's plugin
# folder. That plugin would load next to this one and run a second collector
# on the same diagnostic bus.
legacy="$plugins/BoostDeck/BoostDeck.xml"
if [ -f "$legacy" ] && grep -q 'text="SupraLink"' "$legacy"; then
    refuse "an older SupraLink is installed in $plugins/BoostDeck. Remove that folder, or put BoostDeck back in it, then install again."
fi
exit 0
