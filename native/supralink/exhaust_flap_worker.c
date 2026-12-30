/* iDriveDeck's MHD+ Suite worker for the exhaust flap
 * (source/native/src/workers/exhaust_flap_worker.c at 9c947a5,
 * https://github.com/inotbarnacle/iDriveDeck, MIT License, Copyright (c) 2026
 * ID6 Apps contributors; windows/Licenses/ID6Apps.txt). SupraLink runs it as
 * the collector's one-shot "--exhaust-flap" mode. Adapted for automatic routing, one write per request and
 * explicit timeout reporting. */
#define _POSIX_C_SOURCE 200809L
#include "tuning_link.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned number(const char *s, unsigned lo, unsigned hi) {
    char *end; unsigned long n = strtoul(s, &end, 10);
    if (!*s || *end || n < lo || n > hi) { fprintf(stderr, "Invalid number: %s\n", s); exit(2); }
    return (unsigned)n;
}

int run_exhaust_flap(int argc, char **argv) {
    const char *host = 0;
    unsigned port = 6801, mode = 3, negative;
    int i, n;
    struct diag_link link;
    struct diag_link_cfg cfg;
    static const unsigned char requests[][6] = {
        {0x2f, 0x60, 0xfd, 0},
        {0x2f, 0x60, 0xfd, 3, 0x14, 0xfe},
        {0x2f, 0x60, 0xfd, 3, 0x23, 0x28}
    };
    static const char *labels[] = {"Exhaust auto", "Exhaust open", "Exhaust closed"};
    unsigned char prefix[] = {0x6f, 0x60, 0xfd, 0};
    unsigned char reply[64];

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--host") && i+1 < argc && !host) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i+1 < argc) port = number(argv[++i], 1, 65535);
        else if (!strcmp(argv[i], "--flap") && i+1 < argc && mode == 3) mode = number(argv[++i], 0, 2);
        else return 2;
    }
    if (mode == 3 || !host) return 2;
    prefix[3] = requests[mode][3];
    diag_link_signals();
    memset(&cfg, 0, sizeof cfg);
    cfg.host = host;
    cfg.port = port;
    cfg.transport = DIAG_HSFZ;
    cfg.kind = DIAG_ONESHOT;
    cfg.dsi_name = "exhaustflap";
    diag_link_init(&link, &cfg);
    if (!diag_link_reserve_oneshot(&link)) {
        puts("Diagnostics busy. Wait a moment and try again.");
        return 0;
    }
    if (tuning_connect(&link, ENET_THEN_MOST)) {
        n = diag_link_request(&link, 0x12, requests[mode], mode ? 6u : 4u,
                              prefix, sizeof prefix, reply, sizeof reply, 1600, &negative);
        if (n >= 4) printf("Confirmed: %s\n", labels[mode]);
        else if (n == -2) printf("%s refused by DME (NRC %02X)\n", labels[mode], negative);
        else if (link.request_timed_out) puts("Timed out. Result unknown.");
        else printf("%s: result unknown\n", labels[mode]);
    }
    diag_link_close(&link);
    return 0;
}
