#!/bin/sh
# Runs before NBTApps installs or upgrades SupraLink (NBT_ACTION is install or
# upgrade). A non-zero exit stops the job before a file is placed, and the
# lines printed here are in the NBTApps install log.
#
# The checks are the ones the Windows installer makes before it installs
# SupraLink: the iDrive software NBTevo_T24081I with its framework libraries,
# a 1280 x 480 display, and no older SupraLink in the BoostDeck plugin folder.
# A head unit has no SHA-256 tool, so the frameworks are matched by size here;
# the Windows installer compares their SHA-256 with
# installer/compatibility-registry.json.
#
# SUPRALINK_TEST_ROOT is for tests/test_nbtapps_package.py only. The agent
# starts hooks with an environment of its own, so it is empty on a car.
root=${SUPRALINK_TEST_ROOT:-}
plugins=${NBT_VAR_PLUGINS_DIR:-/var/opt/hmi/data/ID5/Plugins}

refuse() {
    echo "SupraLink cannot be installed: $*"
    exit 1
}

firmware=
for file in "$root/opt/sys/etc/nbt_version.txt" "$root/etc/nbt_version.txt"; do
    if [ -f "$file" ]; then
        firmware=$(sed -n 's/.*\(NBTevo_[A-Z0-9]*\).*/\1/p' "$file")
        [ -n "$firmware" ] && break
    fi
done
case "$firmware" in
    NBTevo_T24081I) ;;
    "") refuse "the head unit's iDrive software version could not be read. SupraLink is built for NBTevo_T24081I." ;;
    *) refuse "SupraLink is built for NBTevo_T24081I, and this head unit runs $firmware." ;;
esac

size() {
    [ -f "$1" ] || return 1
    set -- $(ls -lL "$1")
    echo "$5"
}
for framework in libAppFramework.A.so:51524 libCoreFramework.A.so:95312; do
    name=${framework%%:*}
    if [ "$(size "$root/opt/hmi/ID5/lib/$name")" != "${framework##*:}" ]; then
        refuse "$name differs from the NBTevo_T24081I framework SupraLink is built against."
    fi
done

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
