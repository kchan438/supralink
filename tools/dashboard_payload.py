"""Read the T24081I dashboard payload used by both release packagers."""
from io import BytesIO
import re
import struct
from xml.etree import ElementTree
from zipfile import ZipFile


DASHBOARD_FILES = (
    "SupraLink.manifest", "SupraLink.xml", "SupraLink_ALL_Images.zip",
    "supralink-collector-qnx", "libSupraLink.so",
)


def check_arm_elf(data, file_type, name):
    if (len(data) < 52 or data[:6] != b"\x7fELF\x01\x01" or
            struct.unpack_from("<HH", data, 16) != (file_type, 40)):
        raise ValueError(f"Unexpected ELF type or architecture in {name}; expected a 32-bit little-endian ARM binary")


SNAPSHOT_ABI = re.compile(rb"SupraLink snapshot ABI: ([1-9][0-9]*)[\n\x00]")


def check_snapshot_pair(collector, dashboard):
    worker_versions = set(SNAPSHOT_ABI.findall(collector))
    plugin_versions = set(SNAPSHOT_ABI.findall(dashboard))
    if len(worker_versions) == 1 and worker_versions == plugin_versions:
        return
    raise ValueError("Snapshot ABI mismatch. Rebuild the collector and plugin together.")


def required_dashboard_images(layout):
    # resources.py generates these sequences. plugin.cpp selects frames by
    # offset at runtime, while the RHMI XML names only the initial image.
    ranges = (
        (51800, 92),               # retained peak marker
        (51400, 42), (51600, 16),  # temperature gauges and shift lights
        (51900, 5), (52000, 6),    # tire colors and selected footer tab
        (53000, 299), (53300, 299),  # pedal bars
    )
    ids = {5100}
    for first, count in ranges:
        ids.update(range(first, first + count))
    names = {f"{image_id}.png" for image_id in ids}
    names.update(f"{model.get('imageId')}.png" for model in layout.iter("imageIdModel"))
    return names


def read_dashboard_payload(directory):
    if not directory.is_dir() or {path.name for path in directory.iterdir()} != set(DASHBOARD_FILES):
        raise ValueError(f"Expected the five native dashboard files in {directory}. Run tools/build-native.sh first.")
    files = {name: (directory / name).read_bytes() for name in DASHBOARD_FILES}
    collector = files["supralink-collector-qnx"]
    check_arm_elf(collector, 2, "supralink-collector-qnx")
    required = (b"/usr/lib/ldqnx.so.2\0", b"libsocket.so.3\0",
                b"/var/opt/hmi/data/ID5/Plugins/SupraLink/gateway-ip.txt\0",
                b"DSYSMOSTServer\0", b"transport: MOST", b"supralink\0",
                b"supralink-tires\0", b"--factory-tires\0")
    if any(s not in collector for s in required) or b"ID6_FAKE_MOST" in collector:
        raise ValueError("Expected the SupraLink vehicle collector with production MOST support")
    if b"SupraLink G-meter polling collector v3" not in collector:
        raise ValueError("Rebuild the SupraLink native collector with G-meter polling before packaging")

    dashboard = files["libSupraLink.so"]
    check_arm_elf(dashboard, 3, "libSupraLink.so")
    check_snapshot_pair(collector, dashboard)
    symbols = (b"/var/opt/hmi/data/ID5/Plugins/SupraLink/supralink-collector-qnx\0",
               b"--factory-tires\0", b"driving.acceleratorPedal\0",
               b"driving.brakeContact\0", b"driving.acceleration\0", b"screen_post_window", b"WARMED UP PSI\0")
    if any(symbol not in dashboard for symbol in symbols):
        raise ValueError("Rebuild the SupraLink native dashboard before packaging")
    if b"SupraLink live boost arc v1\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with live boost arc before packaging")

    manifest = ElementTree.fromstring(files["SupraLink.manifest"])
    registration = {
        "name": "SupraLink", "type": "App", "file": "{pluginDir}/SupraLink",
        "config/autoStart": "yes",
        "config/dependencies/pluginAppConnector/type": "Etch",
        "config/dependencies/pluginAppConnector/id": "243",
        "config/dependencies/pluginAppConnector/asyncCallbacks": "yes",
        "config/parameters/DescFile": "{pluginDir}/SupraLink.xml",
        "config/parameters/ImageDBFile": "{pluginDir}/SupraLink_ALL_Images.zip",
    }
    if manifest.tag != "plugin":
        raise ValueError("Expected the SupraLink plugin manifest")
    for field, expected in registration.items():
        node = manifest
        for tag in field.split("/"):
            matches = node.findall(tag)
            if len(matches) != 1:
                raise ValueError(f"Expected the SupraLink plugin manifest to contain exactly one {tag} in {field}")
            node = matches[0]
        if len(node) or (node.text or "").strip() != expected:
            raise ValueError(f"Expected the SupraLink plugin manifest to specify {field} as {expected}")
    layout = ElementTree.fromstring(files["SupraLink.xml"])
    if [app.get("text") for app in layout.findall("pluginApp")] != ["SupraLink"]:
        raise ValueError("Expected a single SupraLink menu entry")
    menu_labels = {widget.get("text") for widget in layout.iter()}
    if not {"SupraLink on full screen", "Tire temperature", "Tire pressure"} <= menu_labels:
        raise ValueError("Rebuild the SupraLink dashboard and its manual tire settings layout before packaging")
    image_db = files["SupraLink_ALL_Images.zip"]
    if len(image_db) >= 1000 * 1024:
        raise ValueError(f"Dashboard image database must be below 1000 KiB (got {len(image_db)} bytes)")
    with ZipFile(BytesIO(image_db)) as images:
        missing = sorted(required_dashboard_images(layout).difference(images.namelist()))
        if missing:
            raise ValueError(f"Dashboard image database is missing {missing[0]}")
        if images.testzip() is not None:
            raise ValueError("Invalid dashboard image database")
    return files
