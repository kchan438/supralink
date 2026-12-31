#ifndef SUPRALINK_TRACKDAY_SCREEN_H
#define SUPRALINK_TRACKDAY_SCREEN_H

namespace topics {
namespace td {
// Shared with trackday_art.py (verified by test_trackday_art.py).
// Secondary font size 19 in topic_atlas.inc renders an exact 14 px body cap height
// (15.1 px on the 1280x480 CID panel, meeting MIL-STD-1472H 2.9 mrad @ 800 mm).
enum {
    GCardX = 12, GCardY = 8, GCardW = 430, GCardH = 384,
    GCenterX = 227, GCenterY = 183, GRadius = 99,
    GDividerY = 330, GReadoutLabelY = 336, GReadoutValY = 356,
    GLatX = 28, GLongX = 227, GTotalX = 426,
    VitalCol1X = 454, VitalCol2X = 812,
    VitalRow1Y = 8, VitalRow2Y = 204,
    VitalW = 348, VitalH = 188,
    VitalBarDX = 14, VitalBarDY = 88, VitalBarW = 319, VitalBarH = 18,
    VitalHeroDY = 32, VitalScaleDY = 115, VitalCaptionDY = 152,
    CardRadius = 9,
    SecondaryFontPx = trackday::MIN_FONT_PX // 19 => 14 px body cap (15.1 px panel cap)
};

// 141-degree lookup table for 140-deg sweep (i = 0..140 => 160 deg down to 20 deg), scaled by 10000.
static const short ArcCos10k[141] = {
    -9397,-9336,-9272,-9205,-9135,-9063,-8988,-8910,-8829,-8746,-8660,-8572,-8480,-8387,-8290,-8192,-8090,-7986,-7880,-7771,
    -7660,-7547,-7431,-7314,-7193,-7071,-6947,-6820,-6691,-6561,-6428,-6293,-6157,-6018,-5878,-5736,-5592,-5446,-5299,-5150,
    -5000,-4848,-4695,-4540,-4384,-4226,-4067,-3907,-3746,-3584,-3420,-3256,-3090,-2924,-2756,-2588,-2419,-2250,-2079,-1908,
    -1736,-1564,-1392,-1219,-1045,-872,-698,-523,-349,-175,0,175,349,523,698,872,1045,1219,1392,1564,1736,1908,2079,2250,2419,
    2588,2756,2924,3090,3256,3420,3584,3746,3907,4067,4226,4384,4540,4695,4848,5000,5150,5299,5446,5592,5736,5878,6018,6157,
    6293,6428,6561,6691,6820,6947,7071,7193,7314,7431,7547,7660,7771,7880,7986,8090,8192,8290,8387,8480,8572,8660,8746,8829,
    8910,8988,9063,9135,9205,9272,9336,9397
};
static const short ArcSin10k[141] = {
    3420,3584,3746,3907,4067,4226,4384,4540,4695,4848,5000,5150,5299,5446,5592,5736,5878,6018,6157,6293,6428,6561,6691,6820,
    6947,7071,7193,7314,7431,7547,7660,7771,7880,7986,8090,8192,8290,8387,8480,8572,8660,8746,8829,8910,8988,9063,9135,9205,
    9272,9336,9397,9455,9511,9563,9613,9659,9703,9744,9781,9816,9848,9877,9903,9925,9945,9962,9976,9986,9994,9998,10000,9998,
    9994,9986,9976,9962,9945,9925,9903,9877,9848,9816,9781,9744,9703,9659,9613,9563,9511,9455,9397,9336,9272,9205,9135,9063,
    8988,8910,8829,8746,8660,8572,8480,8387,8290,8192,8090,7986,7880,7771,7660,7547,7431,7314,7193,7071,6947,6820,6691,6561,
    6428,6293,6157,6018,5878,5736,5592,5446,5299,5150,5000,4848,4695,4540,4384,4226,4067,3907,3746,3584,3420
};

inline int roundNearest(double v) {
    return int(v < 0.0 ? v - 0.5 : v + 0.5);
}

inline void putPixel(Screen& s, int x, int y, unsigned char color) {
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT)
        s.next[y * WIDTH + x] = color;
}

inline void squareOutline(Screen& s, int x, int y, int w, int h, int borderW, unsigned char color) {
    if (w <= 0 || h <= 0 || borderW <= 0) return;
    s.rect(x, y, w, borderW, color);
    s.rect(x, y + h - borderW, w, borderW, color);
    s.rect(x, y + borderW, borderW, h - 2 * borderW, color);
    s.rect(x + w - borderW, y + borderW, borderW, h - 2 * borderW, color);
}

inline void thickLine(Screen& s, int x0, int y0, int x1, int y1, int thickness, unsigned char color) {
    const int dx = x1 - x0, dy = y1 - y0;
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    const int steps = ax > ay ? ax : ay;
    if (steps == 0) {
        s.rect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness, color);
        return;
    }
    for (int i = 0; i <= steps; ++i) {
        const int x = x0 + (i * dx) / steps;
        const int y = y0 + (i * dy) / steps;
        s.rect(x - thickness / 2, y - thickness / 2, thickness, thickness, color);
    }
}

inline void filledDisc(Screen& s, int cx, int cy, int r, unsigned char color) {
    for (int dy = -r; dy <= r; ++dy) {
        int dx = r;
        while (dx > 0 && dx * dx + dy * dy > r * r) --dx;
        if (dx * dx + dy * dy <= r * r)
            s.rect(cx - dx, cy + dy, 2 * dx + 1, 1, color);
    }
}

// Rounded rectangle outline of thickness borderW (used for 4 px Warn/Critical alert card frames
// and 1 px corner/center status pills; never used on horizontal gauge bars, which stay rx=0).
inline void roundedOutline(Screen& s, int x, int y, int w, int h, int rad, int borderW, unsigned char color) {
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            if (px >= rad + borderW && px < w - rad - borderW &&
                py >= borderW && py < h - borderW) {
                continue;
            }
            int dx = 0, dy = 0;
            bool inCorner = false;
            if (px < rad && py < rad) { dx = rad - 1 - px; dy = rad - 1 - py; inCorner = true; }
            else if (px >= w - rad && py < rad) { dx = px - (w - rad); dy = rad - 1 - py; inCorner = true; }
            else if (px < rad && py >= h - rad) { dx = rad - 1 - px; dy = py - (h - rad); inCorner = true; }
            else if (px >= w - rad && py >= h - rad) { dx = px - (w - rad); dy = py - (h - rad); inCorner = true; }

            if (inCorner) {
                const int d2 = dx * dx + dy * dy;
                const int outer2 = rad * rad;
                const int innerR = rad > borderW ? (rad - borderW) : 0;
                const int inner2 = innerR * innerR;
                if (d2 <= outer2 && d2 >= inner2)
                    putPixel(s, x + px, y + py, color);
            } else if (px < borderW || px >= w - borderW || py < borderW || py >= h - borderW) {
                putPixel(s, x + px, y + py, color);
            }
        }
    }
}

inline void filledRoundedBox(Screen& s, int x, int y, int w, int h, int rad, unsigned char fillCol, unsigned char borderCol) {
    for (int py = 0; py < h; ++py) {
        int inset = 0;
        if (py < rad) {
            const int dy = rad - 1 - py;
            while (inset < rad && (rad - 1 - inset) * (rad - 1 - inset) + dy * dy > rad * rad) ++inset;
        } else if (py >= h - rad) {
            const int dy = py - (h - rad);
            while (inset < rad && (rad - 1 - inset) * (rad - 1 - inset) + dy * dy > rad * rad) ++inset;
        }
        if (w - 2 * inset > 0)
            s.rect(x + inset, y + py, w - 2 * inset, 1, fillCol);
    }
    roundedOutline(s, x, y, w, h, rad, 1, borderCol);
}

// Tabular numeral advance: digits 0-9 already share width 36 in topic_atlas.inc;
// equalize leading '-' (21) and '+' (37) to 37 on signed numbers so decimals and
// units never shift, while keeping "--" missing placeholders compact.
inline int tabularCharAdvance(char c, int size, bool signSlot = true) {
    const int gIdx = (signSlot && (c == '-' || c == '+')) ? Screen::glyph('+') : Screen::glyph(c);
    return (int(font[gIdx].width) * size + 32) / 64;
}

inline int tabularMeasure(const char* str, int size) {
    const bool isDashes = (str[0] == '-' && str[1] == '-');
    int total = 0;
    for (unsigned idx = 0; str[idx]; ++idx)
        total += tabularCharAdvance(str[idx], size, !isDashes && idx == 0);
    return total;
}

// Draw string with tabular numeric & sign slots.
inline int tabularDraw(Screen& s, int x, int y, int size, int band, const char* str) {
    if (size < 1 || !*str) return 0;
    const bool isDashes = (str[0] == '-' && str[1] == '-');
    const int startX = x;
    for (unsigned idx = 0; str[idx]; ++idx) {
        const char c = str[idx];
        const Glyph& g = font[Screen::glyph(c)];
        const int slotW = tabularCharAdvance(c, size, !isDashes && idx == 0);
        const int glyphW = (int(g.width) * size + 32) / 64;
        const int padX = (slotW - glyphW) / 2;
        const int h = (80 * size) / 64;
        if (x + slotW > WIDTH || y + h > HEIGHT) break;
        for (int j = 0; j < h; ++j) {
            for (int i = 0; i < glyphW; ++i) {
                const unsigned sx = unsigned(i * 64 / size);
                if (sx >= g.width) continue;
                const unsigned alpha = fontMask[g.offset + unsigned(j * 64 / size) * g.width + sx];
                if (alpha < 12) continue;
                int level = int((alpha + 15) / 16);
                if (level < 1) level = 1;
                if (level > 16) level = 16;
                s.next[(y + j) * WIDTH + x + padX + i] = (unsigned char)Screen::ink(band, level);
            }
        }
        x += slotW;
    }
    return x - startX;
}

// Crisp '<' glyph aligned to SecondaryFontPx (not present in topic_atlas.inc chars[]).
inline int drawLessThan(Screen& s, int x, int y, unsigned char color) {
    for (int i = 0; i < 5; ++i) {
        s.rect(x + 5 - i, y + 6 + i, 2, 1, color);
        s.rect(x + 5 - i, y + 14 - i, 2, 1, color);
    }
    return 8;
}

inline int badgeBandFor(trackday::StateBand b) {
    if (b == trackday::BandWarn) return 3;
    if (b == trackday::BandCritical) return 4;
    return 0; // neutral #b4c5cc for IDLE / STALE / NO DATA — never amber!
}

inline void paintCardAlertAndBadge(Screen& s, int cardX, int cardY, int cardW, int cardH, trackday::StateBand band) {
    if (trackday::isAlert(band)) {
        const int inkBand = band == trackday::BandCritical ? 4 : 3;
        roundedOutline(s, cardX, cardY, cardW, cardH, CardRadius, trackday::ALERT_BORDER_PX,
                       (unsigned char)Screen::ink(inkBand, 16));
    }
    const char* badge = trackday::badgeText(band);
    if (!badge[0]) return;
    const int bBand = badgeBandFor(band);
    const int textW = s.measure(badge, SecondaryFontPx);
    const int bw = textW + 18 < 68 ? 68 : textW + 18;
    const int bh = 25;
    const int bx = cardX + cardW - bw - 10;
    const int by = cardY + 7;
    filledRoundedBox(s, bx, by, bw, bh, 5, TD_BADGE_BG, (unsigned char)Screen::ink(bBand, 16));
    s.label(bx + (bw - textW) / 2, by + 1, SecondaryFontPx, bBand, badge, bw);
}

// Opaque center pill for NO DATA on G-meter so crosshairs, rings, and hub rings
// never cut across the text.
inline void paintCenteredNoDataPill(Screen& s, int cx, int cy) {
    const char* txt = "NO DATA";
    const int tw = s.measure(txt, SecondaryFontPx);
    const int bw = tw + 22;
    const int bh = 26;
    const int bx = cx - bw / 2;
    const int by = cy - bh / 2;
    filledRoundedBox(s, bx, by, bw, bh, 5, TD_BADGE_BG, TD_BORDER);
    s.label(bx + (bw - tw) / 2, by + 2, SecondaryFontPx, 0, txt, bw);
}

struct ZoneSpec {
    double fromFrac;
    double toFrac;
    int inkBand;          // 1 cold, 2 operating, 3 warn, 4 critical
    unsigned char dimCol; // TD_ZONE_*
};

struct TickMark {
    double frac;
    int inkBand;
};

inline unsigned char dimZoneCol(double frac, const ZoneSpec* zones, unsigned zoneCount) {
    for (unsigned i = 0; i < zoneCount; ++i) {
        if (i + 1 == zoneCount || frac < zones[i].toFrac)
            return zones[i].dimCol;
    }
    return TD_ZONE_OPERATING;
}

inline void paintMajorScaleTicksAndLabels(
    Screen& s, int bx, int by, int bw, int bh,
    unsigned majorDivisions, unsigned minorDivisions, bool majorTicksOnly,
    const char* const* majorLabels)
{
    const unsigned tickDivs = majorTicksOnly ? majorDivisions : minorDivisions;
    for (unsigned i = 0; i <= tickDivs; ++i) {
        const int tx = bx + roundNearest((double(i) / double(tickDivs)) * (bw - 1));
        const bool isMajor = majorTicksOnly || ((i * majorDivisions) % minorDivisions == 0);
        if (isMajor) {
            s.rect(tx == bx + bw - 1 ? tx - 1 : tx, by + bh + 1, 2, 6, TD_BORDER);
        } else {
            s.rect(tx, by + bh + 2, 1, 3, TD_CROSSHAIR);
        }
    }

    const int labelY = by + bh + 8;
    for (unsigned i = 0; i <= majorDivisions; ++i) {
        const char* lbl = majorLabels[i];
        const int lw = tabularMeasure(lbl, SecondaryFontPx);
        const int tx = bx + roundNearest((double(i) / double(majorDivisions)) * (bw - 1));
        const int lx = (i == 0) ? bx : (i == majorDivisions ? (bx + bw - lw) : (tx - lw / 2));
        tabularDraw(s, lx, labelY, SecondaryFontPx, 0, lbl);
    }
}

// Rectangular (rx = 0, flat square ends) horizontal bar renderer for SolidBar and
// SegmentedBar (MajorTicks hardcoded always on):
// - Zero corner rounding on base track, zone backgrounds, active fill, and NO DATA box.
// - All lit segments share one uniform color determined by confirmed StateBand
//   (muted gray #b4c5cc when BandStale or <2,000 RPM BandIdle!).
// - Segmented fill uses nearest-slice rounding (litSegmentCount: 40 slices = 5 F / 2.5 PSI).
// - SolidBar enforces a 2 px minimum visible fill sliver whenever valFrac > 0.
inline void paintHorizontalBar(
    Screen& s, int bx, int by, int bw, int bh,
    double valFrac, trackday::StateBand band,
    bool segmented, unsigned segCount,
    const ZoneSpec* zones, unsigned zoneCount,
    const TickMark* marks, unsigned markCount,
    unsigned majorDivisions, unsigned minorDivisions,
    const char* const* majorLabels)
{
    const double clampedFrac = trackday::clampVal(valFrac, 0.0, 1.0);
    const unsigned char litCol = (unsigned char)Screen::ink(trackday::barFillInkBand(band), 16);

    if (band == trackday::BandMissing) {
        s.rect(bx, by, bw, bh, TD_MUTED_TRACK);
        squareOutline(s, bx, by, bw, bh, 1, TD_BORDER);
    } else if (segmented && segCount > 0) {
        const int gap = 1;
        const int segW = (bw - int(segCount - 1) * gap) / int(segCount);
        const unsigned litCount = trackday::litSegmentCount(clampedFrac, segCount);
        for (unsigned i = 0; i < segCount; ++i) {
            const double segMid = (double(i) + 0.5) / double(segCount);
            const int sx = bx + int(i) * (segW + gap);
            const unsigned char col = (i < litCount) ? litCol : dimZoneCol(segMid, zones, zoneCount);
            s.rect(sx, by, segW, bh, col);
        }
    } else {
        s.rect(bx, by, bw, bh, TD_TRACK);
        for (unsigned z = 0; z < zoneCount; ++z) {
            const int x0 = bx + roundNearest(zones[z].fromFrac * bw);
            const int x1 = bx + roundNearest(zones[z].toFrac * bw);
            if (x1 > x0) s.rect(x0, by, x1 - x0, bh, zones[z].dimCol);
        }
        if (clampedFrac > 0.0) {
            int fillW = roundNearest(clampedFrac * bw);
            if (fillW < int(trackday::SOLID_BAR_MIN_FILL_PX))
                fillW = int(trackday::SOLID_BAR_MIN_FILL_PX);
            if (fillW > bw) fillW = bw;
            s.rect(bx, by, fillW, bh, litCol);
        }
    }

    if (band != trackday::BandMissing) {
        for (unsigned m = 0; m < markCount; ++m) {
            const double f = trackday::clampVal(marks[m].frac, 0.0, 1.0);
            const int mx = bx + roundNearest(f * (bw - 2));
            s.rect(mx, by - 3, 2, bh + 6, (unsigned char)Screen::ink(marks[m].inkBand, 16));
        }
    }

    paintMajorScaleTicksAndLabels(s, bx, by, bw, bh, majorDivisions, minorDivisions, segmented, majorLabels);
}

// Variant F: Whisker range-band bar + downward chevron (Garmin GI 275 / C-130 EIDS inspired):
// - Thin neutral horizontal spine + fixed rectangular (rx = 0) semantic range bands
// - Neutral vertical end caps + threshold whiskers
// - Bold downward chevron colored white (Cold/Operating), amber (Warn), red (Crit),
//   or muted gray (#b4c5cc) when BandIdle (<2,000 RPM) or BandStale.
inline void paintWhiskerBar(
    Screen& s, int bx, int by, int bw, int bh,
    double valFrac, trackday::StateBand band,
    const ZoneSpec* zones, unsigned zoneCount,
    const TickMark* marks, unsigned markCount,
    unsigned majorDivisions, unsigned minorDivisions,
    const char* const* majorLabels)
{
    const int midY = by + bh / 2;
    const int bandH = 10;
    const int bandY = midY - bandH / 2;

    if (band == trackday::BandMissing) {
        s.rect(bx, midY - 1, bw, 3, TD_BORDER);
        s.rect(bx, midY - 8, 2, 17, TD_BORDER);
        s.rect(bx + bw - 2, midY - 8, 2, 17, TD_BORDER);
        paintMajorScaleTicksAndLabels(s, bx, by, bw, bh, majorDivisions, minorDivisions, false, majorLabels);
        return;
    }

    // Thin neutral spine + fixed rectangular (rx = 0) semantic range bands.
    s.rect(bx, midY - 1, bw, 3, TD_CROSSHAIR);
    for (unsigned z = 0; z < zoneCount; ++z) {
        const int x0 = bx + roundNearest(zones[z].fromFrac * bw);
        const int x1 = bx + roundNearest(zones[z].toFrac * bw);
        if (x1 > x0) {
            const int shade = zones[z].inkBand == 2 ? 14 : (zones[z].inkBand == 1 ? 8 : 12);
            s.rect(x0, bandY, x1 - x0, bandH, (unsigned char)Screen::ink(zones[z].inkBand, shade));
        }
    }

    // Neutral vertical end caps (whisker bounds).
    const unsigned char capCol = (unsigned char)Screen::ink(0, 15);
    s.rect(bx, midY - 8, 2, 17, capCol);
    s.rect(bx + bw - 2, midY - 8, 2, 17, capCol);

    // Threshold whisker lines across the band.
    for (unsigned m = 0; m < markCount; ++m) {
        const double f = trackday::clampVal(marks[m].frac, 0.0, 1.0);
        const int mx = bx + roundNearest(f * (bw - 2));
        s.rect(mx, bandY - 4, 2, bandH + 8, (unsigned char)Screen::ink(marks[m].inkBand, 16));
    }

    paintMajorScaleTicksAndLabels(s, bx, by, bw, bh, majorDivisions, minorDivisions, false, majorLabels);

    // Bold downward chevron pointer with 2 px TD_BG dark halo for glare separation.
    const double clampedFrac = trackday::clampVal(valFrac, 0.0, 1.0);
    const int px = bx + roundNearest(clampedFrac * (bw - 1));
    unsigned char ptrCol = TD_WHITE;
    if (trackday::isMutedGaugeState(band)) {
        ptrCol = (unsigned char)Screen::ink(0, 16); // muted #b4c5cc on IDLE or STALE!
    } else if (band == trackday::BandCritical) {
        ptrCol = (unsigned char)Screen::ink(4, 16);
    } else if (band == trackday::BandWarn) {
        ptrCol = (unsigned char)Screen::ink(3, 16);
    }

    const int tipY = bandY + bandH - 1;
    const int chevH = 12; // topY = tipY - 12 (halfW = 7 at top)
    // Pass 1: 2 px dark halo around triangle
    for (int row = -2; row <= chevH + 1; ++row) {
        const int yRow = tipY - (row < 0 ? 0 : (row > chevH ? chevH : row)) + (row < 0 ? -row : (row > chevH ? -(row - chevH) : 0));
        const int effRow = row < 0 ? 0 : (row > chevH ? chevH : row);
        const int hw = (effRow * 7 + chevH / 2) / chevH + 2;
        s.rect(px - hw, yRow, 2 * hw + 1, 1, TD_BG);
    }
    // Pass 2: crisp downward triangle core
    for (int row = 0; row <= chevH; ++row) {
        const int hw = (row * 7 + chevH / 2) / chevH;
        s.rect(px - hw, tipY - row, 2 * hw + 1, 1, ptrCol);
    }
}

inline void arcPoint(int cx, int cy, int r, int degStep, int& outX, int& outY) {
    if (degStep < 0) degStep = 0;
    if (degStep > 140) degStep = 140;
    outX = cx + (r * int(ArcCos10k[degStep]) + (ArcCos10k[degStep] >= 0 ? 5000 : -5000)) / 10000;
    outY = cy - (r * int(ArcSin10k[degStep]) + 5000) / 10000;
}

inline void drawThickArcSpan(Screen& s, int cx, int cy, int rInner, int rOuter, int step0, int step1, unsigned char col) {
    if (step0 < 0) step0 = 0;
    if (step1 > 140) step1 = 140;
    if (step1 < step0) return;
    for (int st = step0; st <= step1; ++st) {
        const int c = int(ArcCos10k[st]), sn = int(ArcSin10k[st]);
        for (int r = rInner; r <= rOuter; ++r) {
            const int px = cx + (r * c + (c >= 0 ? 5000 : -5000)) / 10000;
            const int py = cy - (r * sn + 5000) / 10000;
            putPixel(s, px, py, col);
            putPixel(s, px + 1, py, col);
        }
    }
}

// Outer-annulus analog needle (rInner..rTip, zero center hub and zero tail below pivot)
// so the needle NEVER crosses over central hero digits. Renders muted gray (#b4c5cc)
// when mutedState is true (BandStale or <2,000 RPM BandIdle).
inline void drawAnalogNeedle(Screen& s, int cx, int cy, int rInner, int rTip, int degStep, bool mutedState) {
    if (degStep < 0) degStep = 0;
    if (degStep > 140) degStep = 140;
    const double ux = double(ArcCos10k[degStep]) / 10000.0;
    const double uy = -double(ArcSin10k[degStep]) / 10000.0;
    const double nx = -uy, ny = ux;
    const double base = double(rInner), tip = double(rTip);
    const double halfSpine = 0.85, halfCore = 2.8, halfHalo = 5.2;

    const int minX = cx - rTip - 8, maxX = cx + rTip + 8;
    const int minY = cy - rTip - 8, maxY = cy + 4;
    const unsigned char coreCol = mutedState ? (unsigned char)Screen::ink(0, 16) : TD_NEEDLE;
    const unsigned char spineCol = mutedState ? (unsigned char)Screen::ink(0, 12) : TD_WHITE;

    for (int py = minY; py <= maxY; ++py) {
        for (int px = minX; px <= maxX; ++px) {
            const double dx = double(px - cx), dy = double(py - cy);
            const double along = dx * ux + dy * uy;
            if (along < base - 2.4 || along > tip + 2.4) continue;
            double perp = dx * nx + dy * ny;
            if (perp < 0.0) perp = -perp;
            if (perp <= halfSpine && along >= base + 2.0 && along <= tip - 1.5) {
                putPixel(s, px, py, spineCol);
            } else if (perp <= halfCore && along >= base && along <= tip) {
                putPixel(s, px, py, coreCol);
            } else if (perp <= halfHalo && along >= base - 2.4 && along <= tip + 2.4) {
                putPixel(s, px, py, TD_BG);
            }
        }
    }
}

inline void paintArcVital(
    Screen& s, int cardX, int cardY,
    trackday::GaugeStyle style,
    const char* valStr, const char* unitStr,
    double valFrac, trackday::StateBand band,
    const ZoneSpec* zones, unsigned zoneCount,
    const TickMark* marks, unsigned markCount,
    unsigned majorDivisions, const char* const* majorLabels)
{
    const bool isNeedle = (style == trackday::ArcNeedle);
    const bool isPtr = (style == trackday::ArcChevron);
    const bool mutedGauge = trackday::isMutedGaugeState(band);
    const int cx = cardX + VitalW / 2;
    const int cy = cardY + 146;
    const int rMid = 82;
    const int halfT = isNeedle ? 5 : 6;
    // Hero digits stay crisp white (#edf4f7) across Cold/Operating/Warn/Critical AND BandIdle!
    const int heroBand = trackday::isDegraded(band) ? 0 : 5;

    if (band == trackday::BandMissing) {
        drawThickArcSpan(s, cx, cy, rMid - halfT, rMid + halfT, 0, 140, TD_MUTED_TRACK);
    } else {
        for (unsigned z = 0; z < zoneCount; ++z) {
            const int s0 = roundNearest(zones[z].fromFrac * 140.0);
            const int s1 = roundNearest(zones[z].toFrac * 140.0);
            const unsigned char zCol = (isNeedle || isPtr)
                ? (unsigned char)(band == trackday::BandStale ? Screen::ink(0, 8) : Screen::ink(zones[z].inkBand, 14))
                : zones[z].dimCol;
            drawThickArcSpan(s, cx, cy, rMid - halfT, rMid + halfT, s0, s1, zCol);
        }
        const int valStep = roundNearest(trackday::clampVal(valFrac, 0.0, 1.0) * 140.0);
        if (!isNeedle && !isPtr && valStep > 0) {
            const int fBand = trackday::barFillInkBand(band);
            drawThickArcSpan(s, cx, cy, rMid - halfT, rMid + halfT, 0, valStep, (unsigned char)Screen::ink(fBand, 16));
        }
        for (unsigned m = 0; m < markCount; ++m) {
            const int ms = roundNearest(trackday::clampVal(marks[m].frac, 0.0, 1.0) * 140.0);
            int x0, y0, x1, y1;
            arcPoint(cx, cy, rMid - halfT - 3, ms, x0, y0);
            arcPoint(cx, cy, rMid + halfT + 3, ms, x1, y1);
            thickLine(s, x0, y0, x1, y1, 2, (unsigned char)Screen::ink(marks[m].inkBand, 16));
        }
        if (isPtr) {
            int tipX, tipY, bX, bY;
            arcPoint(cx, cy, rMid + halfT + 2, valStep, tipX, tipY);
            arcPoint(cx, cy, rMid - halfT - 11, valStep, bX, bY);
            const unsigned char ptrCol = mutedGauge ? (unsigned char)Screen::ink(0, 16) : TD_WHITE;
            thickLine(s, bX, bY, tipX, tipY, 5, TD_BG);
            thickLine(s, bX, bY, tipX, tipY, 3, ptrCol);
        } else if (isNeedle) {
            drawAnalogNeedle(s, cx, cy, rMid - halfT - 15, rMid + halfT + 4, valStep, mutedGauge);
        }
    }

    // Major radial scale labels (hardcoded always on, SecondaryFontPx = 19 => 14 px body cap).
    for (unsigned i = 0; i <= majorDivisions; ++i) {
        const int st = roundNearest((double(i) / double(majorDivisions)) * 140.0);
        int lx, ly;
        const int labelR = (i == 0 || i == majorDivisions) ? (rMid + halfT + 8) : (rMid + halfT + 15);
        arcPoint(cx, cy, labelR, st, lx, ly);
        const int lw = tabularMeasure(majorLabels[i], SecondaryFontPx);
        const int drawX = (i == 0) ? (lx - lw - 4)
                        : (i == majorDivisions) ? (lx + 4)
                        : (lx - lw / 2);
        tabularDraw(s, drawX, ly - 10, SecondaryFontPx, 0, majorLabels[i]);
    }

    // Unobstructed centered crisp white hero readout inside central sanctuary (r <= 56 px).
    const int heroSize = 38;
    const int heroW = tabularMeasure(valStr, heroSize);
    const int heroY = cy - 49;
    tabularDraw(s, cx - heroW / 2, heroY, heroSize, heroBand, valStr);
    if (band != trackday::BandMissing && unitStr[0]) {
        const int uw = s.measure(unitStr, SecondaryFontPx);
        s.label(cx - uw / 2, heroY + 34, SecondaryFontPx, 0, unitStr, VitalW);
    }
}

// Fixed-right-anchor hero readout for horizontal bar modes: digits right-align to
// numRightX and the unit starts at numRightX + 8 so 99 <-> 100 never shifts the unit!
inline void paintBarHeroReadout(
    Screen& s, int cardX, int cardY,
    const char* valStr, const char* unitStr, trackday::StateBand band)
{
    const int heroSize = 42;
    const int heroBand = trackday::isDegraded(band) ? 0 : 5; // white #edf4f7 across all live states (incl. BandIdle!)
    const int numRightX = cardX + 128;
    const int numW = tabularMeasure(valStr, heroSize);
    const int numX = numRightX - numW < cardX + 14 ? cardX + 14 : numRightX - numW;
    const int heroY = cardY + VitalHeroDY;
    tabularDraw(s, numX, heroY, heroSize, heroBand, valStr);
    if (band != trackday::BandMissing && unitStr[0]) {
        const int base = heroY + Screen::baseRow(heroSize);
        s.label(numRightX + 8, base - Screen::baseRow(SecondaryFontPx), SecondaryFontPx, 0, unitStr, 80);
    }
}

inline void paintTempCaption(Screen& s, int x, int y, trackday::FluidKind kind, bool fahrenheit) {
    char wBuf[24], cBuf[24];
    const int warnDisp = roundNearest(fahrenheit ? trackday::fluidWarnF(kind) : trackday::fluidWarnC(kind));
    const int critDisp = roundNearest(fahrenheit ? trackday::fluidCriticalF(kind) : trackday::fluidCriticalC(kind));
    snprintf(wBuf, sizeof wBuf, "Warn %d^", warnDisp);
    snprintf(cBuf, sizeof cBuf, "Crit %d^%s", critDisp, fahrenheit ? "F" : "C");
    int cx = x;
    cx += s.label(cx, y, SecondaryFontPx, 0, wBuf, 180);
    s.rect(cx + 5, y + 10, 2, 2, (unsigned char)Screen::ink(0, 14)); // crisp middle dot
    s.label(cx + 13, y, SecondaryFontPx, 0, cBuf, 200);
}

// Static Oil Pressure caption (trackday-hmi-guide@71b7200):
// - When BandIdle (<2,000 RPM): "Alerts paused <2,000 RPM"
// - Otherwise: "Warn <45 · Crit <35 PSI" (or "Warn <3.1 · Crit <2.4 bar" in metric),
//   appending "(no RPM)" if RPM is missing/stale so the driver knows idle gating is unavailable.
inline void paintPressureCaption(
    Screen& s, int x, int y, const trackday::OilPressureEval& ev, bool metricBar)
{
    const unsigned char mutedInk = (unsigned char)Screen::ink(0, 15);
    int cx = x;
    if (ev.band == trackday::BandIdle) {
        cx += s.label(cx, y, SecondaryFontPx, 0, "Alerts paused ", 180);
        cx += drawLessThan(s, cx, y, mutedInk);
        s.label(cx, y, SecondaryFontPx, 0, "2,000 RPM", VitalBarW - (cx - x));
        return;
    }

    char wNum[24], cTail[48];
    const char* noRpmSuffix = (!ev.rpmAvailable && !trackday::isDegraded(ev.band)) ? " (no RPM)" : "";
    if (metricBar) {
        number(wNum, sizeof wNum, barFromPsi(ev.warnFloorPsi), 1); // 3.1
        char cNum[16];
        number(cNum, sizeof cNum, barFromPsi(ev.critFloorPsi), 1); // 2.4
        snprintf(cTail, sizeof cTail, "%s bar%s", cNum, noRpmSuffix);
    } else {
        snprintf(wNum, sizeof wNum, "%d", roundNearest(ev.warnFloorPsi)); // 45
        snprintf(cTail, sizeof cTail, "%d PSI%s", roundNearest(ev.critFloorPsi), noRpmSuffix); // 35 PSI
    }
    cx += s.label(cx, y, SecondaryFontPx, 0, "Warn ", 80);
    cx += drawLessThan(s, cx, y, mutedInk);
    cx += tabularDraw(s, cx, y, SecondaryFontPx, 0, wNum);
    s.rect(cx + 5, y + 10, 2, 2, mutedInk);
    cx += 13;
    cx += s.label(cx, y, SecondaryFontPx, 0, "Crit ", 80);
    cx += drawLessThan(s, cx, y, mutedInk);
    s.label(cx, y, SecondaryFontPx, 0, cTail, VitalBarW - (cx - x));
}

inline void paintFluidCard(
    Screen& s, int cardX, int cardY,
    trackday::FluidKind kind, unsigned channel, unsigned holdIdx,
    const snapshot& data, uint64_t staleMask, bool fahrenheit, uint64_t now,
    const trackday::Config& cfg, uint64_t* nextConfirmMs)
{
    const bool present = (data.valid & BIT(channel)) != 0;
    const bool isStale = present && ((staleMask & BIT(channel)) != 0);
    const double celsius = present ? data.value[channel] : 0.0;
    const trackday::StateBand band = s.trackdayFluidFilter[unsigned(kind)].update(
        kind, celsius, present, isStale, now, nextConfirmMs);

    paintCardAlertAndBadge(s, cardX, cardY, VitalW, VitalH, band);

    const double liveDisp = fahrenheit ? trackday::toFahrenheit(celsius) : celsius;
    const double shownDisp = s.trackdayHold[holdIdx].update(now, liveDisp, band);
    char valStr[24];
    if (band == trackday::BandMissing) snprintf(valStr, sizeof valStr, "--");
    else snprintf(valStr, sizeof valStr, "%d", roundNearest(shownDisp));
    const char* unitStr = fahrenheit ? "^F" : "^C";

    const double coldFrac = trackday::tempScaleFraction(trackday::FLUID_COLD_C, fahrenheit);
    const double warnFrac = trackday::tempScaleFraction(trackday::fluidWarnC(kind), fahrenheit);
    const double critFrac = trackday::tempScaleFraction(trackday::fluidCriticalC(kind), fahrenheit);
    const ZoneSpec zones[4] = {
        {0.0, coldFrac, 1, TD_ZONE_COLD},
        {coldFrac, warnFrac, 2, TD_ZONE_OPERATING},
        {warnFrac, critFrac, 3, TD_ZONE_WARN},
        {critFrac, 1.0, 4, TD_ZONE_CRITICAL}
    };
    const TickMark marks[3] = {
        {coldFrac, 1},
        {warnFrac, 3},
        {critFrac, 4}
    };
    static const char* const labelsF[5] = {"100", "150", "200", "250", "300"};
    static const char* const labelsC[5] = {"40", "70", "100", "130", "160"};
    const char* const* scaleLabels = fahrenheit ? labelsF : labelsC;
    const double valFrac = present ? trackday::tempScaleFraction(celsius, fahrenheit) : 0.0;

    if (cfg.gaugeStyle >= trackday::ArcFill && cfg.gaugeStyle <= trackday::ArcNeedle) {
        paintArcVital(s, cardX, cardY, cfg.gaugeStyle, valStr, unitStr, valFrac, band,
                      zones, 4, marks, 3, 4, scaleLabels);
    } else if (cfg.gaugeStyle == trackday::WhiskerBar) {
        paintBarHeroReadout(s, cardX, cardY, valStr, unitStr, band);
        paintWhiskerBar(s, cardX + VitalBarDX, cardY + VitalBarDY, VitalBarW, VitalBarH,
                        valFrac, band, zones, 4, marks, 3, 4, 8, scaleLabels);
    } else {
        paintBarHeroReadout(s, cardX, cardY, valStr, unitStr, band);
        paintHorizontalBar(s, cardX + VitalBarDX, cardY + VitalBarDY, VitalBarW, VitalBarH,
                           valFrac, band, cfg.gaugeStyle == trackday::SegmentedBar,
                           trackday::TEMP_SEGMENTS, zones, 4, marks, 3,
                           4, 8, scaleLabels);
    }
    paintTempCaption(s, cardX + VitalBarDX, cardY + VitalCaptionDY, kind, fahrenheit);
}

inline void paintOilPressureCard(
    Screen& s, int cardX, int cardY, unsigned holdIdx,
    const snapshot& data, uint64_t staleMask, bool metricBar, uint64_t now,
    const trackday::Config& cfg, uint64_t* nextConfirmMs)
{
    const bool psiOk = (data.valid & BIT(PRESSURE)) != 0;
    const bool psiStale = psiOk && ((staleMask & BIT(PRESSURE)) != 0);
    const bool rpmOk = (data.valid & BIT(::RPM)) != 0;
    const bool rpmStale = rpmOk && ((staleMask & BIT(::RPM)) != 0);

    const double psi = psiOk ? data.value[PRESSURE] : 0.0;
    const double rpm = rpmOk ? data.value[::RPM] : 0.0;
    const trackday::OilPressureEval ev = s.trackdayOilpFilter.update(
        psi, psiOk, psiStale,
        rpm, rpmOk, rpmStale,
        now, nextConfirmMs);

    paintCardAlertAndBadge(s, cardX, cardY, VitalW, VitalH, ev.band);

    const double liveDisp = metricBar ? barFromPsi(psi) : psi;
    const double shownDisp = s.trackdayHold[holdIdx].update(now, liveDisp, ev.band);
    char valStr[24];
    if (ev.band == trackday::BandMissing) snprintf(valStr, sizeof valStr, "--");
    else if (metricBar) number(valStr, sizeof valStr, shownDisp, 2);
    else snprintf(valStr, sizeof valStr, "%d", roundNearest(shownDisp));
    const char* unitStr = metricBar ? "bar" : "PSI";

    const double critFrac = trackday::pressureScaleFraction(ev.critFloorPsi, metricBar);
    const double warnFrac = trackday::pressureScaleFraction(ev.warnFloorPsi, metricBar);
    const ZoneSpec zones[3] = {
        {0.0, critFrac, 4, TD_ZONE_CRITICAL},
        {critFrac, warnFrac, 3, TD_ZONE_WARN},
        {warnFrac, 1.0, 2, TD_ZONE_OPERATING}
    };
    // Static red Crit (<35 PSI / 2.4 bar) + static amber Warn (<45 PSI / 3.1 bar) markers (zero sliding ticks!).
    const TickMark marks[2] = {
        {critFrac, 4},
        {warnFrac, 3}
    };
    static const char* const labelsPsi[6] = {"0", "20", "40", "60", "80", "100"};
    static const char* const labelsBar[8] = {"0", "1", "2", "3", "4", "5", "6", "7"};
    const char* const* scaleLabels = metricBar ? labelsBar : labelsPsi;
    const unsigned majorDivs = metricBar ? 7u : 5u;
    const unsigned minorDivs = metricBar ? 14u : 10u;
    const double valFrac = psiOk ? trackday::pressureScaleFraction(psi, metricBar) : 0.0;

    if (cfg.gaugeStyle >= trackday::ArcFill && cfg.gaugeStyle <= trackday::ArcNeedle) {
        paintArcVital(s, cardX, cardY, cfg.gaugeStyle, valStr, unitStr, valFrac, ev.band,
                      zones, 3, marks, 2, majorDivs, scaleLabels);
    } else if (cfg.gaugeStyle == trackday::WhiskerBar) {
        paintBarHeroReadout(s, cardX, cardY, valStr, unitStr, ev.band);
        paintWhiskerBar(s, cardX + VitalBarDX, cardY + VitalBarDY, VitalBarW, VitalBarH,
                        valFrac, ev.band, zones, 3, marks, 2, majorDivs, minorDivs, scaleLabels);
    } else {
        paintBarHeroReadout(s, cardX, cardY, valStr, unitStr, ev.band);
        paintHorizontalBar(s, cardX + VitalBarDX, cardY + VitalBarDY, VitalBarW, VitalBarH,
                           valFrac, ev.band, cfg.gaugeStyle == trackday::SegmentedBar,
                           trackday::OIL_PRESSURE_SEGMENTS, zones, 3, marks, 2,
                           majorDivs, minorDivs, scaleLabels);
    }
    paintPressureCaption(s, cardX + VitalBarDX, cardY + VitalCaptionDY, ev, metricBar);
}

// --- Left G-Meter Panel (Clean rings, Cardinal peaks, Axis G-bars & 4 tracers) ---

inline unsigned char gRampColor(double magnitude, bool stale, double alpha01) {
    int shade = roundNearest(trackday::clampVal(alpha01, 0.0, 1.0) * 16.0);
    if (shade < 1) shade = 1;
    if (shade > 16) shade = 16;
    if (stale) return (unsigned char)Screen::ink(0, shade);
    const trackday::GCoachBand cb = trackday::classifyGMagnitude(magnitude, true, false);
    if (cb == trackday::GCoachNeutral) return (unsigned char)(TD_RAMP_NEUTRAL + shade - 1);
    if (cb == trackday::GCoachGreen) return (unsigned char)(TD_RAMP_GREEN + shade - 1);
    return (unsigned char)(TD_RAMP_MID + shade - 1);
}

inline int gTextBand(double magnitude, bool stale) {
    if (stale) return 0;
    const trackday::GCoachBand cb = trackday::classifyGMagnitude(magnitude, true, false);
    return cb == trackday::GCoachGreen ? 2 : 5;
}

inline bool isTrailCanvasPixel(unsigned char px) {
    return px == TD_PANEL ||
           (px >= TD_RAMP_NEUTRAL && px < TD_RAMP_NEUTRAL + 48);
}

inline void fillTriangle(
    Screen& s, double x0, double y0, double x1, double y1, double x2, double y2,
    unsigned char col, bool preserveGrid)
{
    double minX = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    double maxX = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    double minY = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    double maxY = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int ix0 = int(minX) - 1, ix1 = int(maxX) + 1;
    int iy0 = int(minY) - 1, iy1 = int(maxY) + 1;
    if (ix0 < GCardX + 4) ix0 = GCardX + 4;
    if (ix1 > GCardX + GCardW - 5) ix1 = GCardX + GCardW - 5;
    if (iy0 < GCardY + 4) iy0 = GCardY + 4;
    if (iy1 > GDividerY - 2) iy1 = GDividerY - 2;

    const double area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area > -1.0 && area < 1.0) return;
    const double sign = area > 0.0 ? 1.0 : -1.0;

    for (int py = iy0; py <= iy1; ++py) {
        const double cy = double(py) + 0.5;
        for (int px = ix0; px <= ix1; ++px) {
            const double cx = double(px) + 0.5;
            const double e0 = ((x1 - x0) * (cy - y0) - (y1 - y0) * (cx - x0)) * sign;
            const double e1 = ((x2 - x1) * (cy - y1) - (y2 - y1) * (cx - x1)) * sign;
            const double e2 = ((x0 - x2) * (cy - y2) - (y0 - y2) * (cx - x2)) * sign;
            if (e0 >= 0.0 && e1 >= 0.0 && e2 >= 0.0) {
                unsigned char& dst = s.next[py * WIDTH + px];
                if (!preserveGrid || isTrailCanvasPixel(dst))
                    dst = col;
            }
        }
    }
}

// Anti-aliased concentric 0.5 / 1.0 / 1.5 g neutral rings (33 / 66 / 99 px).
inline void paintNeutralRings(Screen& s, int cx, int cy, int radius) {
    const double r05 = double(radius) / 3.0;
    const double r10 = double(radius) * 2.0 / 3.0;
    const double r15 = double(radius);
    const int span = radius + 3;
    for (int dy = -span; dy <= span; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= HEIGHT) continue;
        for (int dx = -span; dx <= span; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= WIDTH) continue;
            const double d = gm::length(double(dx), double(dy));
            if (d > r15 + 1.5) continue;

            double dist10 = d - r10;
            if (dist10 < 0.0) dist10 = -dist10;
            if (dist10 < 1.35) {
                int sh = roundNearest((1.0 - dist10 / 1.35) * 15.0) + 1;
                if (sh > 16) sh = 16;
                s.next[py * WIDTH + px] = (unsigned char)(TD_RAMP_RING + sh - 1);
                continue;
            }

            double dist05 = d - r05;
            if (dist05 < 0.0) dist05 = -dist05;
            double dist15 = d - r15;
            if (dist15 < 0.0) dist15 = -dist15;
            const double dm = dist05 < dist15 ? dist05 : dist15;
            if (dm < 1.05) {
                int sh = roundNearest((1.0 - dm / 1.05) * 15.0) + 1;
                if (sh > 16) sh = 16;
                s.next[py * WIDTH + px] = (unsigned char)(TD_RAMP_MINOR + sh - 1);
            }
        }
    }
}

inline void formatGDigits(char* out, unsigned cap, double g, bool withSign) {
    const double clean = trackday::cleanZeroG(g);
    number(out, cap, clean, 2, withSign);
}

inline void paintGCrossLayout(
    Screen& s, const trackday::GSnapshot& snap)
{
    const int cx = GCenterX, cy = GCenterY;
    const bool missing = (snap.band == trackday::BandMissing);
    const bool stale = (snap.band == trackday::BandStale);
    const int inner = 15, segs = 12, step = 7, segThick = 5, barW = 20;
    const int armLen = segs * step; // 84 px => outer radius 15 + 84 = 99 == GRadius

    const double liveMag[4] = {
        (!missing && snap.lon < 0.0) ? -snap.lon : 0.0,
        (!missing && snap.lon > 0.0) ? snap.lon : 0.0,
        (!missing && snap.lat < 0.0) ? -snap.lat : 0.0,
        (!missing && snap.lat > 0.0) ? snap.lat : 0.0
    };
    const int dirX[4] = {0, 0, -1, 1};
    const int dirY[4] = {-1, 1, 0, 0};
    const gm::Direction peakIdx[4] = {gm::Brake, gm::Accel, gm::Left, gm::Right};

    for (int a = 0; a < 4; ++a) {
        const unsigned activeSegs = missing
            ? 0u
            : trackday::litSegmentCount(liveMag[a] / trackday::G_SCALE_RADIUS, unsigned(segs));
        for (int i = 0; i < segs; ++i) {
            const double segG = ((double(i) + 0.5) / double(segs)) * trackday::G_SCALE_RADIUS;
            const bool active = unsigned(i) < activeSegs;
            unsigned char col = missing ? TD_MUTED_TRACK : TD_TRACK;
            if (active) {
                col = stale ? (unsigned char)Screen::ink(0, 16) : gRampColor(segG, false, 1.0);
            }
            const int r0 = inner + i * step;
            if (dirY[a] != 0) {
                const int sy = dirY[a] < 0 ? (cy - r0 - segThick) : (cy + r0);
                s.rect(cx - barW / 2, sy, barW, segThick, col);
            } else {
                const int sx = dirX[a] < 0 ? (cx - r0 - segThick) : (cx + r0);
                s.rect(sx, cy - barW / 2, segThick, barW, col);
            }
        }
        const int r10 = inner + (armLen * 2) / 3;
        if (dirY[a] != 0) s.rect(cx - barW / 2 - 3, cy + dirY[a] * r10, barW + 6, 1, TD_RING_MAJOR);
        else s.rect(cx + dirX[a] * r10, cy - barW / 2 - 3, 1, barW + 6, TD_RING_MAJOR);

        if (!missing) {
            const gm::Value pk = snap.cardinalPeak[peakIdx[a]];
            const double pkVal = pk.valid ? pk.value : 0.0;
            if (pk.valid && pkVal > 0.01) {
                const double clamped = trackday::clampVal(pkVal / trackday::G_SCALE_RADIUS, 0.0, 1.0);
                const int rp = inner + roundNearest(clamped * armLen);
                if (dirY[a] != 0) s.rect(cx - barW / 2 - 5, cy + dirY[a] * rp - 1, barW + 10, 2, TD_WHITE);
                else s.rect(cx + dirX[a] * rp - 1, cy - barW / 2 - 5, 2, barW + 10, TD_WHITE);
            }
            char pStr[16];
            formatGDigits(pStr, sizeof pStr, pkVal, false);
            const int pBand = (!pk.valid || stale) ? 0 : gTextBand(pkVal, false);
            const int pw = tabularMeasure(pStr, SecondaryFontPx);
            if (a == 0) tabularDraw(s, cx - pw / 2, cy - GRadius - 22, SecondaryFontPx, pBand, pStr);
            else if (a == 1) tabularDraw(s, cx - pw / 2, cy + GRadius + 4, SecondaryFontPx, pBand, pStr);
            else if (a == 2) tabularDraw(s, cx - GRadius - 8 - pw, cy - 10, SecondaryFontPx, pBand, pStr);
            else tabularDraw(s, cx + GRadius + 8, cy - 10, SecondaryFontPx, pBand, pStr);
        }
    }

    if (!missing) {
        filledDisc(s, cx, cy, 8, TD_BORDER);
        filledDisc(s, cx, cy, 6, TD_PANEL);
    }

    tabularDraw(s, cx + 18, cy - inner - armLen - 7, SecondaryFontPx, 0, "1.5");
    tabularDraw(s, cx + 18, cy - inner - (armLen * 2) / 3 - 7, SecondaryFontPx, 5, "1.0");
    tabularDraw(s, cx + 18, cy - inner - armLen / 3 - 7, SecondaryFontPx, 0, "0.5");

    s.label(cx - 20 - s.measure("BRK", SecondaryFontPx), cy - GRadius + 1, SecondaryFontPx, 0, "BRK", 70);
    s.label(cx - 20 - s.measure("ACC", SecondaryFontPx), cy + GRadius - 21, SecondaryFontPx, 0, "ACC", 70);
    s.label(cx - GRadius + 4, cy - 31, SecondaryFontPx, 0, "L", 40);
    s.label(cx + GRadius - 4 - s.measure("R", SecondaryFontPx), cy - 31, SecondaryFontPx, 0, "R", 40);

    if (missing) {
        paintCenteredNoDataPill(s, cx, cy);
    }
}

inline void paintGPanel(Screen& s, uint64_t now, const trackday::Config& cfg) {
    static trackday::GSnapshot snap;
    static trackday::GViewPoint pts[trackday::G_MAX_TRAIL_SAMPLES];

    if (s.trackdayTrace) {
        s.trackdayTrace->snapshot(now, cfg.persistence, valuedisplay::showStale(), snap);
    } else {
        __builtin_memset(&snap, 0, sizeof snap);
        snap.band = trackday::BandMissing;
    }

    const char* gTitle = cfg.gLayout == trackday::BarCross ? "G-FORCE BARS" : "G-FORCE";
    s.label(GCardX + 14, GCardY + 9, SecondaryFontPx, 0, gTitle, 180);
    paintCardAlertAndBadge(s, GCardX, GCardY, GCardW, GCardH, snap.band);

    const int cx = GCenterX, cy = GCenterY, rad = GRadius;
    const bool missing = (snap.band == trackday::BandMissing);
    const bool stale = (snap.band == trackday::BandStale);

    if (cfg.gLayout == trackday::BarCross) {
        paintGCrossLayout(s, snap);
    } else {
        paintNeutralRings(s, cx, cy, rad);

        if (cfg.gLayout == trackday::CardinalPeaks) {
            for (int step = 1; step <= 5; ++step) {
                const int d = (rad * step + 3) / 6;
                const bool major = (step % 2) == 0;
                const int dr = major ? 2 : 1;
                const unsigned char dc = major ? TD_RING_MAJOR : TD_CROSSHAIR;
                filledDisc(s, cx + d, cy, dr, dc);
                filledDisc(s, cx - d, cy, dr, dc);
                filledDisc(s, cx, cy + d, dr, dc);
                filledDisc(s, cx, cy - d, dr, dc);
            }
            const int brkW = s.measure("BRK", SecondaryFontPx), accW = s.measure("ACC", SecondaryFontPx);
            s.label(cx - brkW / 2, cy - rad - 43, SecondaryFontPx, 0, "BRK", 80);
            s.label(cx - accW / 2, cy + rad + 22, SecondaryFontPx, 0, "ACC", 80);

            char pStr[16];
            const gm::Direction dirs[4] = {gm::Brake, gm::Accel, gm::Left, gm::Right};
            for (int d = 0; d < 4; ++d) {
                const gm::Value pk = snap.cardinalPeak[dirs[d]];
                const double pv = pk.valid ? pk.value : 0.0;
                formatGDigits(pStr, sizeof pStr, pv, false);
                const int pb = (!pk.valid || stale) ? 0 : gTextBand(pv, false);
                const int pw = tabularMeasure(pStr, SecondaryFontPx);
                if (d == 0) tabularDraw(s, cx - pw / 2, cy - rad - 23, SecondaryFontPx, pb, pStr);
                else if (d == 1) tabularDraw(s, cx - pw / 2, cy + rad + 2, SecondaryFontPx, pb, pStr);
                else if (d == 2) {
                    const int lw = s.measure("L", SecondaryFontPx);
                    s.label(cx - rad - 10 - lw, cy - 21, SecondaryFontPx, 0, "L", 40);
                    tabularDraw(s, cx - rad - 10 - pw, cy + 1, SecondaryFontPx, pb, pStr);
                } else {
                    s.label(cx + rad + 10, cy - 21, SecondaryFontPx, 0, "R", 40);
                    tabularDraw(s, cx + rad + 10, cy + 1, SecondaryFontPx, pb, pStr);
                }
            }
        } else {
            s.rect(cx - rad, cy, 2 * rad + 1, 1, TD_CROSSHAIR);
            s.rect(cx, cy - rad, 1, 2 * rad + 1, TD_CROSSHAIR);
            const int brkW = s.measure("BRK", SecondaryFontPx), accW = s.measure("ACC", SecondaryFontPx);
            s.label(cx - brkW / 2, cy - rad - 23, SecondaryFontPx, 0, "BRK", 80);
            s.label(cx - accW / 2, cy + rad + 4, SecondaryFontPx, 0, "ACC", 80);
            const int lw = s.measure("L", SecondaryFontPx);
            s.label(cx - rad - 10 - lw, cy - 10, SecondaryFontPx, 0, "L", 40);
            s.label(cx + rad + 10, cy - 10, SecondaryFontPx, 0, "R", 40);
        }

        if (missing) {
            paintCenteredNoDataPill(s, cx, cy);
        } else {
            const unsigned n = trackday::GTrace::projectTrail(
                snap, cfg.persistence, double(cx), double(cy), double(rad),
                pts, trackday::G_MAX_TRAIL_SAMPLES);

            if (cfg.tracerStyle == trackday::TracerSlice && n >= 2) {
                for (unsigned i = 0; i + 1 < n; ++i) {
                    const trackday::GViewPoint& a = pts[i];
                    const trackday::GViewPoint& b = pts[i + 1];
                    if (b.gapBefore) continue;
                    if (trackday::isNonDegenerateSlice(double(cx), double(cy), a.x, a.y, b.x, b.y)) {
                        const unsigned char wCol = gRampColor(b.magnitude, stale, 0.08 + 0.42 * b.sliceFade);
                        fillTriangle(s, double(cx), double(cy), a.x, a.y, b.x, b.y, wCol, true);
                    }
                }
                for (unsigned i = 0; i + 1 < n; ++i) {
                    const trackday::GViewPoint& a = pts[i];
                    const trackday::GViewPoint& b = pts[i + 1];
                    if (b.gapBefore) continue;
                    const int thick = 1 + roundNearest(1.0 + 2.0 * b.sliceFade);
                    const unsigned char lCol = gRampColor(b.magnitude, stale, 0.18 + 0.80 * b.sliceFade);
                    thickLine(s, roundNearest(a.x), roundNearest(a.y),
                              roundNearest(b.x), roundNearest(b.y), thick, lCol);
                }
                const trackday::GViewPoint& last = pts[n - 1];
                thickLine(s, cx, cy, roundNearest(last.x), roundNearest(last.y), 2,
                          gRampColor(last.magnitude, stale, 0.55));
            } else if (cfg.tracerStyle == trackday::TracerLine && n >= 2) {
                for (unsigned i = 0; i + 1 < n; ++i) {
                    const trackday::GViewPoint& a = pts[i];
                    const trackday::GViewPoint& b = pts[i + 1];
                    if (b.gapBefore) continue;
                    const int thick = 2 + roundNearest(2.5 * b.ageFrac);
                    thickLine(s, roundNearest(a.x), roundNearest(a.y),
                              roundNearest(b.x), roundNearest(b.y), thick,
                              gRampColor(b.magnitude, stale, 0.15 + 0.80 * b.ageFrac));
                }
            } else if (cfg.tracerStyle == trackday::TracerDots) {
                for (unsigned i = 0; i < n; ++i) {
                    const trackday::GViewPoint& p = pts[i];
                    const int dr = 2 + roundNearest(3.8 * p.ageFrac);
                    filledDisc(s, roundNearest(p.x), roundNearest(p.y), dr,
                               gRampColor(p.magnitude, stale, 0.18 + 0.72 * p.ageFrac));
                }
            } else if (cfg.tracerStyle == trackday::TracerRibbon && n >= 2) {
                for (unsigned i = 0; i + 1 < n; ++i) {
                    const trackday::GViewPoint& a = pts[i];
                    const trackday::GViewPoint& b = pts[i + 1];
                    if (b.gapBefore) continue;
                    const double dx = b.x - a.x, dy = b.y - a.y;
                    const double len = gm::length(dx, dy);
                    if (len < 0.5) continue;
                    const double nx = -dy / len, ny = dx / len;
                    const double w0 = 6.0 * a.ageFrac, w1 = 6.0 * b.ageFrac;
                    const unsigned char rCol = gRampColor(b.magnitude, stale, 0.15 + 0.70 * b.ageFrac);
                    fillTriangle(s, a.x + nx * w0, a.y + ny * w0,
                                 b.x + nx * w1, b.y + ny * w1,
                                 b.x - nx * w1, b.y - ny * w1, rCol, false);
                    fillTriangle(s, a.x + nx * w0, a.y + ny * w0,
                                 b.x - nx * w1, b.y - ny * w1,
                                 a.x - nx * w0, a.y - ny * w0, rCol, false);
                }
            }

            if (n > 0) {
                const trackday::GViewPoint& dot = pts[n - 1];
                const int dx = roundNearest(dot.x), dy = roundNearest(dot.y);
                const trackday::GCoachBand cb = trackday::classifyGMagnitude(dot.magnitude, true, stale);
                if (stale) {
                    filledDisc(s, dx, dy, 9, TD_BG);
                    filledDisc(s, dx, dy, 7, (unsigned char)Screen::ink(0, 16));
                } else if (cb == trackday::GCoachNeutral) {
                    filledDisc(s, dx, dy, 9, TD_BG);
                    filledDisc(s, dx, dy, 7, TD_WHITE);
                } else {
                    filledDisc(s, dx, dy, 9, TD_WHITE);
                    filledDisc(s, dx, dy, 7, gRampColor(dot.magnitude, false, 1.0));
                }
            }
        }

        for (int ringIdx = 1; ringIdx <= 3; ++ringIdx) {
            const int rRing = (rad * ringIdx) / 3;
            const int rDiag = (rRing * 707 + 500) / 1000;
            const char* rTxt = ringIdx == 1 ? "0.5" : (ringIdx == 2 ? "1.0" : "1.5");
            tabularDraw(s, cx + rDiag + 3, cy - rDiag - 17, SecondaryFontPx, ringIdx == 2 ? 5 : 0, rTxt);
        }
    }

    const double shownLat = s.trackdayHold[4].update(now, snap.lat, snap.band);
    const double shownLon = s.trackdayHold[5].update(now, snap.lon, snap.band);
    const double shownTot = s.trackdayHold[6].update(now, snap.total, snap.band);

    const int valBand = (missing || stale) ? 0 : 5;
    if (missing) {
        tabularDraw(s, GLatX, GReadoutValY, 21, 0, "--");
        const int mw = tabularMeasure("--", 21);
        tabularDraw(s, GLongX - mw / 2, GReadoutValY, 21, 0, "--");
        const int tw = tabularMeasure("--", 22);
        tabularDraw(s, GTotalX - tw, GReadoutValY - 1, 22, 0, "--");
    } else {
        char numBuf[16], fullBuf[20];
        formatGDigits(numBuf, sizeof numBuf, shownLat, true);
        snprintf(fullBuf, sizeof fullBuf, "%sg", numBuf);
        tabularDraw(s, GLatX, GReadoutValY, 21, valBand, fullBuf);

        formatGDigits(numBuf, sizeof numBuf, shownLon, true);
        snprintf(fullBuf, sizeof fullBuf, "%sg", numBuf);
        const int lw = tabularMeasure(fullBuf, 21);
        tabularDraw(s, GLongX - lw / 2, GReadoutValY, 21, valBand, fullBuf);

        formatGDigits(numBuf, sizeof numBuf, shownTot, false);
        snprintf(fullBuf, sizeof fullBuf, "%sg", numBuf);
        const int tw = tabularMeasure(fullBuf, 22);
        tabularDraw(s, GTotalX - tw, GReadoutValY - 1, 22, valBand, fullBuf);
    }
}

} // namespace td

inline void Screen::paintTrackday(const snapshot& data, uint64_t stale, bool fahrenheit, uint64_t now) {
    const trackday::Config& cfg = trackday::currentConfig();
    trackdayNextAlertMs = 0;
    td::paintGPanel(*this, now, cfg);

    // Right 2x2 critical vitals grid: Oil Pressure top-left (alertPolicy.priorityOrder #1,
    // closest to the G-meter / LHD driver), followed by Oil Temp, Coolant Temp, Trans Temp.
    // Every card evaluates its own confirmed StateBand independently so simultaneous
    // Critical cards stay equally loud (Principle 20).
    td::paintOilPressureCard(*this, td::VitalCol1X, td::VitalRow1Y, 3, data, stale, bar, now, cfg, &trackdayNextAlertMs);
    td::paintFluidCard(*this, td::VitalCol2X, td::VitalRow1Y, trackday::OilTemp, OIL, 0, data, stale, fahrenheit, now, cfg, &trackdayNextAlertMs);
    td::paintFluidCard(*this, td::VitalCol1X, td::VitalRow2Y, trackday::CoolantTemp, COOLANT, 1, data, stale, fahrenheit, now, cfg, &trackdayNextAlertMs);
    td::paintFluidCard(*this, td::VitalCol2X, td::VitalRow2Y, trackday::TransTemp, TRANS, 2, data, stale, fahrenheit, now, cfg, &trackdayNextAlertMs);
}
} // namespace topics
#endif
