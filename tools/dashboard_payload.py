"""Read the T24081I dashboard payload used by both release packagers."""
from hashlib import sha256
from io import BytesIO
import re
import struct
from xml.etree import ElementTree
from zipfile import ZipFile


def release_tag(value):
    """A release number suitable for a Windows filename and a Git tag."""
    # The portable path repeats the tag in the folder and executable names.
    if len(value) > 32:
        raise ValueError("release numbers must be at most 32 characters")
    if (".." in value or value.endswith(".lock") or
            not re.fullmatch(r"v?[0-9][A-Za-z0-9.+-]*[A-Za-z0-9]|v?[0-9]", value)):
        raise ValueError("expected a release number such as v0.1.0-beta.6")
    return value


def release_archive_stem(tag, component):
    return f"SupraLink-{tag}-T24081I-{component}"


DASHBOARD_FILES = (
    "SupraLink.manifest", "SupraLink.xml", "SupraLink_ALL_Images.zip",
    "SupraLink_ALL_Widgets.zip", "supralink-collector-qnx", "libSupraLink.so",
)
# SupraLink's own connector. It must not be one the NBTApps catalogue lists as
# taken (https://catalogue.nbtapps.com/v1/hmi-ids.json), so that SupraLink
# installs next to BoostDeck (100) and the other add-on apps.
DASHBOARD_CONNECTOR = "130"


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
        (52010, 6),                # footer tabs with Head unit stats shown
        (52020, 6), (52030, 7),    # with MHD+, and with MHD+ and Head unit stats
        (52040, 2),                # the Bootmod3 page's own footer, six and seven tabs
        (52042, 2),                # the MG Flasher page's own footer, six and seven tabs
        (53000, 299), (53300, 299),  # pedal bars
    )
    ids = {5100, 5101}            # imperial and metric Overview faces
    for first, count in ranges:
        ids.update(range(first, first + count))
    names = {f"{image_id}.png" for image_id in ids}
    names.update(f"{model.get('imageId')}.png" for model in layout.iter("imageIdModel"))
    return names


def options_row(app, dashboard, text):
    """A button in Options or in one of its folders, and the id of the state that shows it."""
    row = dashboard.find(f"optionComponents/button[@text='{text}']")
    if row is not None:
        return row, dashboard.get("id")
    for folder in dashboard.findall("optionComponents/button[@action]"):
        opener = app.find(f"actions/hmiAction[@id='{folder.get('action')}']")
        state = None if opener is None else app.find(
            f"hmiStates/hmiState[@id='{opener.get('target')}'][@parentId='{dashboard.get('id')}']")
        row = None if state is None else state.find(f"components/button[@text='{text}']")
        if row is not None:
            return row, state.get("id")
    return None, None


def validate_dashboard_menu(layout):
    title = "SupraLink"
    apps = layout.findall("pluginApp")
    if len(apps) != 1 or apps[0].get("applicationType") != "VehicleInformation" or apps[0].get("text") != title:
        raise ValueError("Expected one SupraLink entry under My Vehicle")
    app = apps[0]
    entries = app.findall("entryButton")
    if len(entries) != 1:
        raise ValueError("Expected one SupraLink entry under My Vehicle")

    action_id = entries[0].get("action")
    targets = [action.get("target") for action in app.findall("actions/hmiAction") if action.get("id") == action_id]
    dashboard = app.find("hmiStates/hmiState[@id='100']")
    if not action_id or targets != ["100"] or dashboard is None or dashboard.get("text") != title:
        raise ValueError("My Vehicle entry must open the SupraLink dashboard")

    fullscreen = dashboard.findall("optionComponents/checkbox[@action='63'][@model='153']")
    if len(fullscreen) != 1 or fullscreen[0].get("text") != f"{title} on full screen":
        raise ValueError("Expected the SupraLink fullscreen checkbox in dashboard Options")

    # The plugin handles focus on state 4410 and binds each setting by action and model ID.
    # Its row sits in Options or in an Options folder (option_order.py), and Back from the
    # submenu returns to that row.
    group, holder = options_row(app, dashboard, "Shift lights")
    menu = app.find(f"hmiStates/hmiState[@id='4410'][@parentId='{holder}']")
    routes = {route.get("id") for route in app.findall("actions/hmiAction[@target='4410'][@id]")}
    if menu is None or group is None or group.get("action") not in routes:
        raise ValueError("Expected the Shift lights submenu in dashboard Options")

    for label, action, model in (("RPM shift lights", "40", "3636"), ("Flash for red alerts", "4413", "4414")):
        rows = menu.findall(f"components/checkbox[@text='{label}']")
        if (len(rows) != 1 or rows[0].get("action") != action or rows[0].get("model") != model
                or app.find(f"actions/raAction[@id='{action}']") is None
                or app.find(f"models/raBoolModel[@id='{model}']") is None):
            raise ValueError(f"Expected the Shift lights checkbox '{label}' with its native action and model")

    # head_unit_stats.h: the option in Developers options, and the hidden last tab it shows.
    stats = app.findall("hmiStates/hmiState[@id='4270'][@parentId='100']/components/checkbox[@text='Show head unit stats']")
    tab = dashboard.find("components/button[@id='356']")
    if (len(stats) != 1 or stats[0].get("action") != "4472" or stats[0].get("model") != "4471"
            or app.find("actions/raAction[@id='4472']") is None or app.find("models/raBoolModel[@id='4471']") is None
            or tab is None or tab.get("action") != "57" or app.find("actions/raAction[@id='57']") is None):
        raise ValueError("Expected the Show head unit stats checkbox and the Head unit stats tab")

    # mhd_menu.py: the hidden tuning tab, shown when the installer wrote
    # tuning-suite, and its Options row; ID6 takes no more than 60 components in one state.
    mhd = dashboard.find("components/button[@id='355']")
    row = dashboard.find("optionComponents/button[@text='MHD+ controls']")
    if (mhd is None or mhd.get("action") != "58" or app.find("actions/raAction[@id='58']") is None
            or row is None or app.find("hmiStates/hmiState[@id='3750'][@parentId='100']") is None):
        raise ValueError("Expected the MHD+ tab and the MHD+ controls in dashboard Options")
    # bm3_menu.py: Bootmod3 on the same tab, with its Options row and the maps state.
    bm3 = dashboard.find("optionComponents/button[@text='Bootmod3 controls']")
    if (bm3 is None or bm3.get("id") != "4501"
            or app.find("actions/hmiAction[@id='4500'][@target='4510']") is None
            or app.find("hmiStates/hmiState[@id='4510'][@parentId='100']") is None):
        raise ValueError("Expected the Bootmod3 controls in dashboard Options")
    # mg_menu.py: MG Flasher on the same tab, with its Options row and main state.
    mg = dashboard.find("optionComponents/button[@text='MG Flasher controls']")
    if (mg is None or mg.get("id") != "4701"
            or app.find("actions/hmiAction[@id='4700'][@target='4710']") is None
            or app.find("hmiStates/hmiState[@id='4710'][@parentId='100']") is None):
        raise ValueError("Expected the MG Flasher controls in dashboard Options")
    if len(list(dashboard.find("components"))) > 60:
        raise ValueError("The SupraLink dashboard holds more than 60 components")


def read_dashboard_payload(directory):
    if not directory.is_dir() or {path.name for path in directory.iterdir()} != set(DASHBOARD_FILES):
        raise ValueError(f"Expected the native dashboard files in {directory}. Run tools/build-native.sh first.")
    files = {name: (directory / name).read_bytes() for name in DASHBOARD_FILES}
    collector = files["supralink-collector-qnx"]
    check_arm_elf(collector, 2, "supralink-collector-qnx")
    required = (b"/usr/lib/ldqnx.so.2\0", b"libsocket.so.3\0",
                b"/var/opt/hmi/data/ID5/Plugins/SupraLink/gateway-ip.txt\0",
                b"/var/opt/hmi/data/ID5/gateway-ip.txt\0", b"169.254.21.3\0",
                b"DSYSMOSTServer\0", b"transport: MOST", b"supralink\0",
                b"supralink-tires\0", b"--factory-tires\0")
    if any(s not in collector for s in required) or b"ID6_FAKE_MOST" in collector:
        raise ValueError("Expected the SupraLink vehicle collector with production MOST support")
    if b"SupraLink G-meter polling collector v3" not in collector:
        raise ValueError("Rebuild the SupraLink native collector with G-meter polling before packaging")

    dashboard = files["libSupraLink.so"]
    check_arm_elf(dashboard, 3, "libSupraLink.so")
    check_snapshot_pair(collector, dashboard)
    symbols = (b"--factory-tires\0", b"driving.acceleratorPedal\0",
               b"driving.brakeContact\0", b"driving.acceleration\0", b"screen_post_window",
               b"WARMED UP %s\0", b"PSI\0", b"bar\0")
    if any(symbol not in dashboard for symbol in symbols):
        raise ValueError("Rebuild the SupraLink native dashboard before packaging")
    if b"SupraLink independent shift lights v2\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with independent shift lights before packaging")
    if b"SupraLink live boost arc v1\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with live boost arc before packaging")

    if b"SupraLink native CID gestures v1\0" not in dashboard:
        raise ValueError("Rebuild the SupraLink native dashboard with CID swipe support")

    if (b"/var/opt/hmi/data/ID5/Plugins/SupraLink/supralink-collector-qnx\0" not in dashboard
            or b"/Plugins/BoostDeck/" in dashboard or b"/Plugins/BoostDeck/" in collector):
        raise ValueError("Rebuild the SupraLink native files for their own SupraLink plugin folder")

    manifest = ElementTree.fromstring(files["SupraLink.manifest"])
    if (manifest.tag != "plugin" or manifest.findtext("name") != "SupraLink"
            or manifest.findtext("file") != "{pluginDir}/SupraLink"
            or manifest.findtext("config/dependencies/pluginAppConnector/id") != DASHBOARD_CONNECTOR
            or manifest.findtext("config/parameters/DescFile") != "{pluginDir}/SupraLink.xml"
            or manifest.findtext("config/parameters/ImageDBFile") != "{pluginDir}/SupraLink_ALL_Images.zip"):
        raise ValueError(f"Expected the SupraLink plugin manifest with connector {DASHBOARD_CONNECTOR}")
    layout = ElementTree.fromstring(files["SupraLink.xml"])
    validate_dashboard_menu(layout)
    widget_db = "SupraLink_ALL_Widgets.zip"
    if manifest.findtext("config/parameters/WidgetDBFile") != "{pluginDir}/" + widget_db:
        raise ValueError("Dashboard manifest does not reference its widget database")
    with ZipFile(BytesIO(files[widget_db])) as widgets:
        if "SupraLinkBodySwipe.pbw" not in widgets.namelist() or not widgets.read("SupraLinkBodySwipe.pbw"):
            raise ValueError("Dashboard widget database is missing SupraLinkBodySwipe.pbw")
        if widgets.testzip() is not None:
            raise ValueError("Invalid dashboard widget database")
    dashboard_state = layout.find(".//hmiState[@id='100']/components")
    if dashboard_state is None or not any(
            widget.get("widgetName") == "SupraLinkBodySwipe" for widget in dashboard_state):
        raise ValueError("Dashboard layout is missing the swipe widget")
    menu_labels = {widget.get("text") for widget in layout.iter()}
    if not {"Tire temperature", "Tire pressure", "Units", "Imperial", "Metric"} <= menu_labels:
        raise ValueError("Rebuild the SupraLink dashboard and its tire and unit settings layout before packaging")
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
