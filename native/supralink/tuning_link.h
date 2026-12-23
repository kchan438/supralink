#ifndef SUPRALINK_TUNING_LINK_H
#define SUPRALINK_TUNING_LINK_H
#include "diag_link.h"
#include <stdio.h>

/* Called once under the one-shot lease, before any diagnostic exchange.
 * A separate worker cannot inherit the dashboard's temporary gateway.
 * Discover only after a failed TCP connect. Never retry a transaction. */
static int tuning_connect(struct diag_link *link) {
    if (!diag_running || link->lock < 0 || link->cfg.kind != DIAG_ONESHOT ||
        link->cfg.transport != DIAG_HSFZ || link->hsfz_seen) return 0;
    if (diag_link_up(link)) return 1;
#ifdef SUPRALINK_INSTALLER_GATEWAY
    if (diag_running && link->cfg.port == 6801) {
        unsigned char ip[4];
        int found = diag_discover_gateway(ip);
        if (found < 0) {
            puts("Multiple gateways. No command sent.");
            return 0;
        }
        if (found && diag_running) {
            char host[16];
            snprintf(host, sizeof host, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
            const char *original = link->cfg.host;
            link->cfg.host = host;
            int connected = diag_link_up(link);
            link->cfg.host = original;
            if (connected) return 1;
        }
    }
#endif
    puts("HSFZ unavailable. Check gateway IP.");
    return 0;
}
#endif
