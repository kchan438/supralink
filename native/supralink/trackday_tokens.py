"""Validate trackday_tokens.json and emit assets/generated/trackday_tokens.inc."""
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
DEFAULT_TOKENS = HERE / "trackday_tokens.json"
DEFAULT_OUT = HERE.parents[1] / "assets" / "generated" / "trackday_tokens.inc"
HEX_RE = re.compile(r"^#[0-9a-fA-F]{6}$")


def parse_rgb(hex_color):
    if not isinstance(hex_color, str) or not HEX_RE.match(hex_color):
        raise ValueError(f"Expected #RRGGBB color, got {hex_color!r}")
    return (int(hex_color[1:3], 16), int(hex_color[3:5], 16), int(hex_color[5:7], 16))


def relative_luminance(rgb):
    channels = []
    for v in rgb:
        s = v / 255.0
        channels.append(s / 12.92 if s <= 0.04045 else ((s + 0.055) / 1.055) ** 2.4)
    return 0.2126 * channels[0] + 0.7152 * channels[1] + 0.0722 * channels[2]


def contrast_ratio(hex_a, hex_b):
    la = relative_luminance(parse_rgb(hex_a))
    lb = relative_luminance(parse_rgb(hex_b))
    lighter, darker = (la, lb) if la >= lb else (lb, la)
    return (lighter + 0.05) / (darker + 0.05)


def load_and_validate(path=DEFAULT_TOKENS):
    tokens = json.loads(Path(path).read_text(encoding="utf-8"))
    colors = tokens["colors"]
    states = colors["states"]

    # Never use amber for stale/unavailable data.
    if states["staleOrUnavailable"].lower() != colors["muted"].lower():
        raise ValueError("staleOrUnavailable must match neutral muted color")
    if states["staleOrUnavailable"].lower() == states["warn"].lower():
        raise ValueError("staleOrUnavailable must never use warn amber")

    # Semantic text & indicators >= 7.0:1 against panel and badgeBg (FAA Exhibit 5.6.2.2.1).
    for bg_name in ("panel", "badgeBg"):
        bg = colors[bg_name]
        for fg_name, fg in (
            ("text", colors["text"]),
            ("white", colors["white"]),
            ("muted", colors["muted"]),
            ("cold", states["cold"]),
            ("operating", states["operating"]),
            ("warn", states["warn"]),
            ("critical", states["critical"]),
            ("staleOrUnavailable", states["staleOrUnavailable"]),
        ):
            ratio = contrast_ratio(fg, bg)
            if ratio < 7.0:
                raise ValueError(f"Contrast {fg_name} ({fg}) on {bg_name} ({bg}) is {ratio:.2f}:1 (< 7.0:1)")

    # Structural borders, rings, and crosshairs >= 3.0:1 against panel.
    panel = colors["panel"]
    for struct_name, fg in (
        ("border", colors["border"]),
        ("ringMinor", colors["structural"]["ringMinor"]),
        ("crosshair", colors["structural"]["crosshair"]),
        ("tickMinor", colors["structural"]["tickMinor"]),
        ("gMeterRings.major1p0", colors["gMeterRings"]["major1p0"]),
    ):
        ratio = contrast_ratio(fg, panel)
        if ratio < 3.0:
            raise ValueError(f"Structural contrast {struct_name} ({fg}) on panel ({panel}) is {ratio:.2f}:1 (< 3.0:1)")

    policy = tokens.get("alertPolicy")
    if not isinstance(policy, dict):
        raise ValueError("Missing alertPolicy (Principle 20)")
    if policy.get("severityOrder") != ["critical", "warn"]:
        raise ValueError("alertPolicy.severityOrder must be ['critical', 'warn']")
    if policy.get("priorityOrder") != ["oilPressure", "coolantTemp", "oilTemp", "transTemp"]:
        raise ValueError("alertPolicy.priorityOrder must be ['oilPressure', 'coolantTemp', 'oilTemp', 'transTemp']")
    hyst = policy.get("hysteresis", {})
    if hyst.get("tempClearDeltaF", 0) <= 0 or hyst.get("oilPressureClearDeltaPsi", 0) <= 0 or hyst.get("minPersistMs", 0) < 100:
        raise ValueError("Invalid alertPolicy.hysteresis parameters")

    fluids = tokens["thresholds"]["fluids"]
    cold_c = fluids["coldBelowC"]
    if round(cold_c * 1.8 + 32, 4) != fluids["coldBelowF"]:
        raise ValueError("coldBelowC and coldBelowF out of sync")
    if fluids.get("scaleC") != [40, 160]:
        raise ValueError("fluids.scaleC must be unified [40, 160]")
    for name in ("oilTemp", "coolantTemp", "transTemp"):
        spec = fluids[name]
        if not (cold_c < spec["warnC"] < spec["criticalC"]):
            raise ValueError(f"Invalid ordering for {name}")
        if round(spec["warnC"] * 1.8 + 32, 4) != spec["warnF"]:
            raise ValueError(f"{name} warnC/warnF out of sync")
        if round(spec["criticalC"] * 1.8 + 32, 4) != spec["criticalF"]:
            raise ValueError(f"{name} criticalC/criticalF out of sync")
        if spec["scaleF"] != [100, 300] or spec["segmentStepF"] != 5:
            raise ValueError(f"{name} must use unified 100-300F (5F step) scale")

    oilp = tokens["thresholds"]["oilPressure"]
    if not (0 < oilp["staticCriticalPsi"] < oilp["staticWarnPsi"] < oilp["scalePsi"][1]):
        raise ValueError("Invalid static Oil Pressure Crit/Warn ordering")
    if oilp["idleGateRpm"] <= 0:
        raise ValueError("idleGateRpm must be positive")
    if oilp["idleStateColor"].lower() != colors["muted"].lower():
        raise ValueError("idleStateColor must match neutral muted color (#b4c5cc)")
    oilp_segs = round((oilp["scalePsi"][1] - oilp["scalePsi"][0]) / float(oilp["segmentStepPsi"]))
    if oilp["scalePsi"] != [0, 100] or oilp["segmentStepPsi"] != 2.5 or oilp_segs != 40:
        raise ValueError("Oil pressure must use 0-100 PSI (2.5 PSI x 40 slices) scale")
    if oilp.get("scaleBar") != [0, 7]:
        raise ValueError("Oil pressure metric scaleBar must be [0, 7]")

    gm = tokens["thresholds"]["gMeter"]
    if gm["scaleRadiusG"] != 1.5 or gm["ringsG"] != [0.5, 1.0, 1.5] or not gm["neutralRings"]:
        raise ValueError("G-meter must keep neutral 0.5 / 1.0 / 1.5 g rings at 1.5 g radius")
    if not (0 < gm["neutralMaxG"] < gm["greenRefG"] <= gm["scaleRadiusG"]):
        raise ValueError("Invalid G-meter neutral/green coaching thresholds")
    if gm["defaultPersistenceSec"] not in gm["persistenceOptionsSec"]:
        raise ValueError("defaultPersistenceSec must be in persistenceOptionsSec")

    return tokens


def hex_u32(hex_color):
    r, g, b = parse_rgb(hex_color)
    return f"0x{r:02x}{g:02x}{b:02x}u"


def render_inc(tokens):
    disp = tokens["display"]
    colors = tokens["colors"]
    states = colors["states"]
    zbg = colors["zoneBackgrounds"]
    struct = colors["structural"]
    rings = colors["gMeterRings"]
    hyst = tokens["alertPolicy"]["hysteresis"]
    fluids = tokens["thresholds"]["fluids"]
    oil = fluids["oilTemp"]
    cool = fluids["coolantTemp"]
    trans = fluids["transTemp"]
    oilp = tokens["thresholds"]["oilPressure"]
    gm = tokens["thresholds"]["gMeter"]
    max_hz = disp["updateRatesHz"]["alphanumericDigitsMaxHz"]
    digit_hold_ms = round(1000.0 / max_hz)
    persist_ms = [round(sec * 1000) for sec in gm["persistenceOptionsSec"]]
    default_persist_idx = gm["persistenceOptionsSec"].index(gm["defaultPersistenceSec"])
    defs = disp["defaults"]
    gstyle_idx = ["solid", "segmented", "arc-fill", "arc-ptr", "arc-needle", "whisker"].index(defs["gaugeStyle"])
    if defs.get("scaleLabels") != "major":
        raise ValueError("display.defaults.scaleLabels must be 'major' (hardcoded always on)")
    glayout_idx = ["rings", "cardinal", "cross"].index(defs["gLayout"])
    tracer_idx = gm["tracerStyles"].index(defs["tracerStyle"])
    if defs["persistenceSec"] != gm["defaultPersistenceSec"]:
        raise ValueError("display.defaults.persistenceSec must match gMeter.defaultPersistenceSec")
    oilp_segs = round((oilp["scalePsi"][1] - oilp["scalePsi"][0]) / float(oilp["segmentStepPsi"]))
    temp_clear_f = float(hyst["tempClearDeltaF"])
    temp_clear_c = temp_clear_f / 1.8

    if disp.get("horizontalBarCornerRadiusPx") != 0:
        raise ValueError("horizontalBarCornerRadiusPx must be 0 (rectangular rx=0 bars)")
    if disp.get("solidBarMinFillPx") != 2:
        raise ValueError("solidBarMinFillPx must be 2")

    lines = [
        "// Generated from native/supralink/trackday_tokens.json by trackday_tokens.py.",
        "// Do not edit by hand.",
        f"enum {{ MIN_FONT_PX = {int(disp['minFontPx'])}, MIN_CAP_HEIGHT_BODY_PX = {int(disp['minCapHeightBodyPx'])}, "
        f"BAR_CORNER_RADIUS_PX = {int(disp['horizontalBarCornerRadiusPx'])}, SOLID_BAR_MIN_FILL_PX = {int(disp['solidBarMinFillPx'])}, "
        f"NORMAL_BORDER_PX = {int(disp['normalBorderPx'])}, ALERT_BORDER_PX = {int(disp['alertBorderPx'])}, "
        f"DIGIT_HOLD_MS = {digit_hold_ms}, ALERT_MIN_PERSIST_MS = {int(hyst['minPersistMs'])} }};",
        f"enum {{ DEFAULT_GAUGE_STYLE = {gstyle_idx}, "
        f"DEFAULT_G_LAYOUT = {glayout_idx}, DEFAULT_TRACER_STYLE = {tracer_idx} }};",
        f"static const bool HERO_DIGITS_ALWAYS_WHITE = {'true' if disp['heroDigitsAlwaysWhite'] else 'false'};",
        f"static const double ALERT_TEMP_CLEAR_DELTA_F = {temp_clear_f:.1f};",
        f"static const double ALERT_TEMP_CLEAR_DELTA_C = {temp_clear_c:.8f};",
        f"static const double ALERT_OILP_CLEAR_DELTA_PSI = {float(hyst['oilPressureClearDeltaPsi']):.1f};",
        "",
        f"static const unsigned RGB_BG = {hex_u32(colors['bg'])};",
        f"static const unsigned RGB_PANEL = {hex_u32(colors['panel'])};",
        f"static const unsigned RGB_BADGE_BG = {hex_u32(colors['badgeBg'])};",
        f"static const unsigned RGB_BORDER = {hex_u32(colors['border'])};",
        f"static const unsigned RGB_TEXT = {hex_u32(colors['text'])};",
        f"static const unsigned RGB_WHITE = {hex_u32(colors['white'])};",
        f"static const unsigned RGB_MUTED = {hex_u32(colors['muted'])};",
        f"static const unsigned RGB_TRACK = {hex_u32(colors['track'])};",
        f"static const unsigned RGB_MUTED_TRACK = {hex_u32(colors['mutedTrack'])};",
        f"static const unsigned RGB_RING_MAJOR = {hex_u32(rings['major1p0'])};",
        f"static const unsigned RGB_RING_MINOR = {hex_u32(struct['ringMinor'])};",
        f"static const unsigned RGB_CROSSHAIR = {hex_u32(struct['crosshair'])};",
        f"static const unsigned RGB_TICK_MINOR = {hex_u32(struct['tickMinor'])};",
        f"static const unsigned RGB_COLD = {hex_u32(states['cold'])};",
        f"static const unsigned RGB_OPERATING = {hex_u32(states['operating'])};",
        f"static const unsigned RGB_WARN = {hex_u32(states['warn'])};",
        f"static const unsigned RGB_CRITICAL = {hex_u32(states['critical'])};",
        f"static const unsigned RGB_STALE = {hex_u32(states['staleOrUnavailable'])};",
        f"static const unsigned RGB_IDLE = {hex_u32(oilp['idleStateColor'])};",
        f"static const unsigned RGB_ZONE_COLD = {hex_u32(zbg['cold'])};",
        f"static const unsigned RGB_ZONE_OPERATING = {hex_u32(zbg['operating'])};",
        f"static const unsigned RGB_ZONE_WARN = {hex_u32(zbg['warn'])};",
        f"static const unsigned RGB_ZONE_CRITICAL = {hex_u32(zbg['critical'])};",
        f"static const unsigned RGB_NEEDLE = {hex_u32(colors['optionalNeedle']['analogRect'])};",
        "",
        f"static const double FLUID_COLD_C = {fluids['coldBelowC']:.1f};",
        f"static const double FLUID_COLD_F = {fluids['coldBelowF']:.1f};",
        f"static const double TEMP_SCALE_MIN_F = {oil['scaleF'][0]:.1f};",
        f"static const double TEMP_SCALE_MAX_F = {oil['scaleF'][1]:.1f};",
        f"static const double TEMP_SCALE_MIN_C = {fluids['scaleC'][0]:.1f};",
        f"static const double TEMP_SCALE_MAX_C = {fluids['scaleC'][1]:.1f};",
        f"enum {{ TEMP_SEGMENT_STEP_F = {int(oil['segmentStepF'])}, "
        f"TEMP_SEGMENTS = {(int(oil['scaleF'][1]) - int(oil['scaleF'][0])) // int(oil['segmentStepF'])} }};",
        f"static const double OIL_WARN_C = {oil['warnC']:.1f}, OIL_CRITICAL_C = {oil['criticalC']:.1f};",
        f"static const double OIL_WARN_F = {oil['warnF']:.1f}, OIL_CRITICAL_F = {oil['criticalF']:.1f};",
        f"static const double COOLANT_WARN_C = {cool['warnC']:.1f}, COOLANT_CRITICAL_C = {cool['criticalC']:.1f};",
        f"static const double COOLANT_WARN_F = {cool['warnF']:.1f}, COOLANT_CRITICAL_F = {cool['criticalF']:.1f};",
        f"static const double TRANS_WARN_C = {trans['warnC']:.1f}, TRANS_CRITICAL_C = {trans['criticalC']:.1f};",
        f"static const double TRANS_WARN_F = {trans['warnF']:.1f}, TRANS_CRITICAL_F = {trans['criticalF']:.1f};",
        "",
        f"static const double OIL_PRESSURE_STATIC_CRIT_PSI = {float(oilp['staticCriticalPsi']):.1f};",
        f"static const double OIL_PRESSURE_STATIC_WARN_PSI = {float(oilp['staticWarnPsi']):.1f};",
        f"static const double OIL_PRESSURE_IDLE_GATE_RPM = {float(oilp['idleGateRpm']):.1f};",
        f"static const double OIL_PRESSURE_SCALE_MIN_PSI = {oilp['scalePsi'][0]:.1f};",
        f"static const double OIL_PRESSURE_SCALE_MAX_PSI = {oilp['scalePsi'][1]:.1f};",
        f"static const double OIL_PRESSURE_SCALE_MIN_BAR = {oilp['scaleBar'][0]:.1f};",
        f"static const double OIL_PRESSURE_SCALE_MAX_BAR = {oilp['scaleBar'][1]:.1f};",
        f"static const double OIL_PRESSURE_SEGMENT_STEP_PSI = {float(oilp['segmentStepPsi']):.1f};",
        f"enum {{ OIL_PRESSURE_SEGMENTS = {oilp_segs} }};",
        "",
        f"static const double G_NEUTRAL_MAX = {gm['neutralMaxG']};",
        f"static const double G_GREEN_REF = {gm['greenRefG']:.1f};",
        f"static const double G_SCALE_RADIUS = {gm['scaleRadiusG']};",
        f"enum {{ G_PERSISTENCE_COUNT = {len(persist_ms)}, G_DEFAULT_PERSISTENCE_INDEX = {default_persist_idx} }};",
        "static const unsigned G_PERSISTENCE_MS[G_PERSISTENCE_COUNT] = {"
        + ", ".join(f"{ms}u" for ms in persist_ms)
        + "};",
        "",
    ]
    return "\n".join(lines)


def main(argv=None):
    args = argv if argv is not None else sys.argv[1:]
    src = Path(args[0]) if len(args) >= 1 else DEFAULT_TOKENS
    dst = Path(args[1]) if len(args) >= 2 else DEFAULT_OUT
    tokens = load_and_validate(src)
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(render_inc(tokens).encode("ascii"))


if __name__ == "__main__":
    main()
