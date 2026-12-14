/* Host workers only: decides what the fake DSI does when a worker falls back to MOST.
 * ID6_FAKE_MOST unset: no library, as on a unit without DSI. "up": a DME answering the gauge DIDs, OBD
 * 01 0C / 01 0D, the MHD slot selector, Max Cooling, the exhaust flap, and the fault code read and clear. "no-server": the library loads
 * but no server answers. "drop": the link is lost at the fifth read. "mhd-refuse": "up", but 2F gets
 * 7F 2F 31. "codes-512" and "codes-513": "up", but 19 02 returns 127 codes in 512 or 513 bytes.
 * "up" also answers iDriveDeck's Bootmod3 requests for CustomROM 011000; "bm3-unknown" reports a ROM
 * outside the profile list (both as in iDriveDeck's fake_most_env.c).
 * ID6_FAKE_MOST_DELAY_MS (0-2000) slows each reply and the close by that much.
 * ID6_FAKE_MOST_GROUPS adds the multi-DID replies of the dashboard groups and cylinders 2-6 alone. "busy"
 * refuses the Overview group once with 7F 22 21, "refuse-ignition" refuses the six-angle group with
 * 7F 22 31, "ignore-ignition" never answers it, and "retard" reports cylinder 3 at 1.0 degree in the
 * six-angle group only.
 * Each bind prints a marker the tests look for; the exit line counts the six-angle group requests. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "most/dsi_abi.h"
#include "fake_dme.h"

int fake_most_binds;   /* most_fake_bind calls in this process */
#define IGNITION_GROUP "224A494A4A4A4C4A4D4A4E4A4F"

static void report(void)
{
    fprintf(stderr, "FAKE-MOST exit unregister_target=%d unregister_client=%d free=%d\n",
            fake_dsi_req_count(0x05), fake_dsi_req_count(0x10), fake_free_calls);
    fprintf(stderr, "FAKE-MOST ignition groups=%d\n", fake_dme_count(IGNITION_GROUP));
}

/* 59 02, the status mask, 127 codes of four bytes, then padding to n bytes. */
static void long_codes(size_t n)
{
    uint8_t b[513];
    size_t i;
    memset(b, 0, sizeof b);
    b[0] = 0x59; b[1] = 0x02; b[2] = 0xFF;
    for (i = 0; i < 127; ++i) {
        b[3 + 4 * i] = 0x01; b[4 + 4 * i] = (uint8_t)(i >> 8); b[5 + 4 * i] = (uint8_t)i; b[6 + 4 * i] = 0x08;
    }
    fake_dme_raw("1902", b, n);
}

int most_fake_bind(void)
{
    static const struct { uint16_t did; uint8_t n, b[2]; } dids[] = {
        {0x4201,2,{0x63,0xca}}, {0x4205,2,{0x31,0xe5}}, {0x5889,2,{0x10,0x4e}}, {0x4a49,2,{0x00,0x4e}},
        {0x580f,1,{0x82,0}}, {0x56d7,2,{0x11,0x69}}, {0x586f,2,{0x09,0xc1}}, {0x4300,2,{0x0b,0xf8}},
        {0x4650,1,{0xb4,0}}, {0x4807,2,{0x13,0x88}},
        {0x59d4,2,{0x34,0xcb}}, {0x5658,2,{0x13,0x87}}, {0x56c1,2,{0x15,0x8c}},
        {0x4ad5,1,{0x80,0}}, {0x4521,2,{0,0x7b}}
    };
    static const uint8_t rpm[] = {0x41,0x0C,0x1A,0xF8}, kph[] = {0x41,0x0D,0x3C}, cleared[] = {0x54};
    static const uint8_t codes[] = {0x59,0x02,0xFF,0x12,0x34,0x56,0x2F,0x0A,0xBC,0xDE,0x08};
    const char *mode = getenv("ID6_FAKE_MOST"), *delay = getenv("ID6_FAKE_MOST_DELAY_MS");
    unsigned i;
    ++fake_most_binds;
    fprintf(stderr, "FAKE-MOST bind %s\n", mode ? mode : "unset");
    if (!mode) return -1;
    int silent_after_probe = !strcmp(mode,"silent-after-probe");
    int refuse_route_after_probe = !strcmp(mode,"no-route-after-probe");
    if(silent_after_probe || refuse_route_after_probe) mode="up";
    fake_dsi_reset();
    atexit(report);
    if (!strcmp(mode,"vehicle")) {
        fake_dme_start(FAKE_UP);
        fake_dsi_set_send_hook(fake_vehicle_get);
        return 0;
    }
    if (!strcmp(mode, "no-server")) { fake_dme_start(FAKE_NO_SERVER); return 0; }
    if (strcmp(mode, "up") && strcmp(mode, "drop") && strcmp(mode, "mhd-refuse") &&
        strcmp(mode, "codes-512") && strcmp(mode, "codes-513") && strcmp(mode, "bm3-unknown")) return -1;
    fake_dme_start(FAKE_UP);
    if (delay && atoi(delay) > 0 && atoi(delay) <= 2000) fake_dme_hold_ms(atoi(delay));
    if (silent_after_probe) fake_dme_silent_window(2, -1);
    if (refuse_route_after_probe) fake_dme_tunnel_refused(2);
    if (!strcmp(mode, "drop")) fake_dme_drop_link_after(5);
    if (!strcmp(mode, "mhd-refuse")) fake_dme_refuse("2F", 0x31, 0);
    if (!strcmp(mode, "codes-512")) long_codes(512);
    if (!strcmp(mode, "codes-513")) long_codes(513);
    for (i = 0; i < sizeof dids / sizeof dids[0]; ++i) fake_dme_plain(dids[i].did, dids[i].b, dids[i].n);
    if (getenv("ID6_FAKE_MOST_GROUPS")) {
        static const uint8_t overview[] = {0x62,0x42,5,0x31,0xe5,0x48,7,0x13,0x88,0x44,0x36,0x12,0xda};
        static const uint8_t oil[] = {0x62,0x48,7,0x13,0x88,0x44,0x36,0x12,0xda};
        static const uint8_t rail[] = {0x62,0x56,0x58,0x13,0x87,0x56,0xc1,0x15,0x8c};
        static const uint8_t ignition[] = {0x62,0x4a,0x49,0,0x66,0x4a,0x4a,0,0x68,
            0x4a,0x4c,0,0x6a,0x4a,0x4d,0,0x6c,0x4a,0x4e,0,0x6e,0x4a,0x4f,0,0x70};
        const char *groups = getenv("ID6_FAKE_MOST_GROUPS");
        uint8_t six[sizeof ignition];
        memcpy(six, ignition, sizeof six);
        if (!strcmp(groups, "retard")) six[12] = 0x0a;
        if (!strcmp(groups, "busy"))
            fake_dme_refuse("22420548074436", 0x21, 1);
        if (!strcmp(groups, "refuse-ignition"))
            fake_dme_refuse(IGNITION_GROUP, 0x31, 0);
        if (!strcmp(groups, "ignore-ignition"))
            fake_dme_ignore(IGNITION_GROUP);
        fake_dme_raw("22420548074436", overview, sizeof overview);
        fake_dme_raw("2248074436", oil, sizeof oil);
        fake_dme_raw("22565856C1", rail, sizeof rail);
        fake_dme_raw(IGNITION_GROUP, six, sizeof six);
        /* Cylinder 1 already has a single reply. Offer both paths for 2-6. */
        for (i = 5; i < sizeof ignition; i += 4)
            fake_dme_plain((ignition[i] << 8) | ignition[i+1], ignition+i+2, 2);
    }
    fake_dme_raw("010C", rpm, sizeof rpm);
    fake_dme_raw("010D", kph, sizeof kph);
    for (i = 0; i < 4; ++i) {   /* 2F 01 <slot> echoes the slot */
        char hex[7];
        uint8_t echo[3] = {0x6F, 0x01, 0};
        echo[2] = (uint8_t)i;
        snprintf(hex, sizeof hex, "2F01%02X", i);
        fake_dme_raw(hex, echo, sizeof echo);
    }
    for (i = 0; i < 2; ++i) {   /* 2F 03 <off|on> echoes Max Cooling */
        char hex[7];
        uint8_t echo[3] = {0x6F, 0x03, 0};
        echo[2] = (uint8_t)i;
        snprintf(hex, sizeof hex, "2F03%02X", i);
        fake_dme_raw(hex, echo, sizeof echo);
    }
    {   /* stock exhaust flap actuator control 2F 60FD: auto, open, closed */
        static const uint8_t flap[] = {0x6F, 0x60, 0xFD, 0x03}, released[] = {0x6F, 0x60, 0xFD, 0x00};
        fake_dme_raw("2F60FD00", released, sizeof released);
        fake_dme_raw("2F60FD0314FE", flap, sizeof flap);
        fake_dme_raw("2F60FD032328", flap, sizeof flap);
    }
    {   /* Bootmod3, from iDriveDeck's fake_most_env.c: identification, map, Active Sound */
        static const uint8_t clear[] = {0x6c, 0x03, 0xf3, 0x01}, define[] = {0x6c, 0x02, 0xf3, 0x01};
        static const uint8_t map[] = {0x7d}, map_read[] = {0x63, 1};
        static const uint8_t sound[] = {0x6e, 0x5f, 0xfd};
        uint8_t rom[258] = {0x62, 0xf3, 0x01};
        const char *profile = !strcmp(mode, "bm3-unknown") ? "BM3_R #UNKNOWN" : "BM3_R #011000";
        memcpy(rom + 3, profile, strlen(profile));
        fake_dme_raw("2C03F301", clear, sizeof clear);
        fake_dme_raw("2C02F30124807FFE5000FF", define, sizeof define);
        fake_dme_raw("22F301", rom, sizeof rom);
        fake_dme_raw("3D14D001D006020101", map, sizeof map);
        fake_dme_raw("2314D001D00601", map_read, sizeof map_read);
        fake_dme_raw("2E5FFD00", sound, sizeof sound);
    }
    fake_dme_raw("1902AF", codes, sizeof codes);
    fake_dme_raw("14FFFFFF", cleared, sizeof cleared);
    return 0;
}
