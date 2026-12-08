"""Read the T24081I dashboard payload used by both release packagers."""
from hashlib import sha256
from io import BytesIO
import re
import struct
from xml.etree import ElementTree
from zipfile import ZipFile


DASHBOARD_FILES = (
    "BoostDeck.manifest", "BoostDeck.xml", "BoostDeck_ALL_Images.zip",
    "BoostDeck_ALL_Widgets.zip", "boostdeck-collector-qnx", "libBoostDeck.so",
)


def check_arm_elf(data, file_type, name):
    if (len(data) < 52 or data[:6] != b"\x7fELF\x01\x01" or
            struct.unpack_from("<HH", data, 16) != (file_type, 40)):
        raise ValueError(f"Unexpected ELF type or architecture in {name}; expected a 32-bit little-endian ARM binary")


# The last bundled collector/plugin pair predates explicit pipe ABI markers.
LEGACY_SNAPSHOT_PAIR = (
    "358269823841ef91a7d765487876e7988cbef89f385b983098f31a66f4186068",
    "d6b9f37c1e475ec2952592d7c3cd2b33b6547e1d35ac11f5f5ecfa4c136acd2f",
)
SNAPSHOT_ABI = re.compile(rb"SupraLink snapshot ABI: ([1-9][0-9]*)[\n\x00]")


def check_snapshot_pair(collector, dashboard):
    worker_versions = set(SNAPSHOT_ABI.findall(collector))
    plugin_versions = set(SNAPSHOT_ABI.findall(dashboard))
    if len(worker_versions) == 1 and worker_versions == plugin_versions:
        return
    if not worker_versions and not plugin_versions:
        if (sha256(collector).hexdigest(), sha256(dashboard).hexdigest()) == LEGACY_SNAPSHOT_PAIR:
            return
    raise ValueError("Snapshot ABI mismatch or unknown legacy pair. Rebuild the collector and plugin together.")


def required_dashboard_images(layout):
    # resources.py generates these sequences. plugin.cpp selects frames by
    # offset at runtime, while the RHMI XML names only the initial image.
    ranges = (
        (51800, 92),               # retained peak marker
        (51400, 44), (51600, 16),  # temperature bars and shift lights
        (51450, 44), (51500, 44),  # temperature bars for the other Bar colors modes
        (51900, 5), (52000, 5),    # tire colors and selected footer tab
        (53000, 299), (53300, 299),  # pedal bars
    )
    ids = {5100, 5101}            # imperial and metric Overview faces
    for first, count in ranges:
        ids.update(range(first, first + count))
    names = {f"{image_id}.png" for image_id in ids}
    names.update(f"{model.get('imageId')}.png" for model in layout.iter("imageIdModel"))
    return names


def read_dashboard_payload(directory):
    if not directory.is_dir() or {path.name for path in directory.iterdir()} != set(DASHBOARD_FILES):
        raise ValueError(f"Expected the native dashboard files in {directory}. Run tools/build-native.sh first.")
    files = {name: (directory / name).read_bytes() for name in DASHBOARD_FILES}
    collector = files["boostdeck-collector-qnx"]
    check_arm_elf(collector, 2, "boostdeck-collector-qnx")
    required = (b"/usr/lib/ldqnx.so.2\0", b"libsocket.so.3\0",
                b"/var/opt/hmi/data/ID5/Plugins/BoostDeck/gateway-ip.txt\0",
                b"DSYSMOSTServer\0", b"transport: MOST", b"supralink\0",
                b"supralink-tires\0", b"--factory-tires\0")
    if any(s not in collector for s in required) or b"ID6_FAKE_MOST" in collector:
        raise ValueError("Expected the SupraLink vehicle collector with production MOST support")
    if b"SupraLink G-meter polling collector v3" not in collector:
        raise ValueError("Rebuild the SupraLink native collector with G-meter polling before packaging")

    dashboard = files["libBoostDeck.so"]
    check_arm_elf(dashboard, 3, "libBoostDeck.so")
    check_snapshot_pair(collector, dashboard)
    symbols = (b"--factory-tires\0", b"driving.acceleratorPedal\0",
               b"driving.brakeContact\0", b"driving.acceleration\0", b"screen_post_window",
               b"WARMED UP %s\0", b"PSI\0", b"bar\0")
    if any(symbol not in dashboard for symbol in symbols):
        raise ValueError("Rebuild the SupraLink native dashboard before packaging")
    if b"SupraLink live boost arc v1\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with live boost arc before packaging")

    if b"SupraLink native CID gestures v1\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with CID swipe support")

    manifest = ElementTree.fromstring(files["BoostDeck.manifest"])
    if manifest.tag != "plugin" or manifest.findtext("name") != "BoostDeck":
        raise ValueError("Expected the BoostDeck plugin manifest")
    widget_db = "BoostDeck_ALL_Widgets.zip"
    if manifest.findtext("config/parameters/WidgetDBFile") != "{pluginDir}/" + widget_db:
        raise ValueError("Dashboard manifest does not reference its widget database")
    with ZipFile(BytesIO(files[widget_db])) as widgets:
        if "SupraLinkBodySwipe.pbw" not in widgets.namelist() or not widgets.read("SupraLinkBodySwipe.pbw"):
            raise ValueError("Dashboard widget database is missing SupraLinkBodySwipe.pbw")
        if widgets.testzip() is not None:
            raise ValueError("Invalid dashboard widget database")
    layout = ElementTree.fromstring(files["BoostDeck.xml"])
    dashboard_state = layout.find(".//hmiState[@id='100']/components")
    if dashboard_state is None or not any(
            widget.get("widgetName") == "SupraLinkBodySwipe" for widget in dashboard_state):
        raise ValueError("Dashboard layout is missing the swipe widget")
    menu_labels = {widget.get("text") for widget in layout.iter()}
    if not {"SupraLink on full screen", "Tire temperature", "Tire pressure", "Units", "Imperial", "Metric"} <= menu_labels:
        raise ValueError("Rebuild the SupraLink dashboard and its tire and unit settings layout before packaging")
    image_db = files["BoostDeck_ALL_Images.zip"]
    if len(image_db) >= 1000 * 1024:
        raise ValueError(f"Dashboard image database must be below 1000 KiB (got {len(image_db)} bytes)")
    with ZipFile(BytesIO(image_db)) as images:
        missing = sorted(required_dashboard_images(layout).difference(images.namelist()))
        if missing:
            raise ValueError(f"Dashboard image database is missing {missing[0]}")
        if images.testzip() is not None:
            raise ValueError("Invalid dashboard image database")
    return files
