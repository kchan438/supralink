#ifndef SUPRALINK_TUNING_LINK_H
#define SUPRALINK_TUNING_LINK_H
#include "diag_link.h"
#include <stdio.h>
#include <unistd.h>

enum tuning_route { ENET_ONLY, ENET_THEN_MOST };

/* Called once under the one-shot lease, before any diagnostic exchange.
 * A separate worker cannot inherit the dashboard's temporary gateway.
 * Discover only after a failed TCP connect. Never retry a transaction. */
static int tuning_connect(struct diag_link *link, enum tuning_route route) {
    if (!diag_running || link->lock < 0 || link->cfg.kind != DIAG_ONESHOT ||
        link->cfg.transport != DIAG_HSFZ || link->hsfz_seen || link->fd >= 0 || link->on_most) return 0;
    if (diag_link_up(link)) return 1;
#ifdef SUPRALINK_INSTALLER_GATEWAY
    if (diag_running && link->cfg.port == 6801) {
        unsigned char ip[4];
        /* Keep one-shot command discovery restricted to link-local ENET. */
        int found = diag_discover_gateway(ip, NULL);
        if (found < 0) {
            puts("Multiple gateways. No command sent.");
            return 0;
        }
        /* The vehicle connection can disappear while collecting replies.
         * Require a current link-local source before trying the candidate. */
        if (found && diag_running && (link->enet_source = diag_gateway_source(ip, NULL)) != 0) {
            char host[16];
            snprintf(host, sizeof host, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
            const char *original = link->cfg.host;
            link->cfg.host = host;
            int connected = diag_link_up(link);
            link->cfg.host = original;
            link->enet_source = 0;
            if (connected) return 1;
        }
    }
#endif
    if (!diag_running) return 0;
    if (route == ENET_ONLY) {
        puts("HSFZ unavailable. Check gateway IP.");
        return 0;
    }
    /* No socket ever connected. Keep the same lease, disable TCP and open
     * the DME tunnel once. Never enter this path in response to a UDS error. */
    link->cfg.host = NULL;
    link->cfg.transport = DIAG_MOST;
    if (diag_link_up(link)) {
        /* Send the route separately from the (possibly multiline) result.
         * If the dashboard has gone away, do not dispatch a command. */
        return write(1, "MOST\n", 5) == 5 && diag_running;
    }
    puts("ENET and MOST unavailable.");
    return 0;
}
#endif
