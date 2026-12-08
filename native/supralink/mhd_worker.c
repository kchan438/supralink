#define _POSIX_C_SOURCE 200809L
#include <string.h>
#include <unistd.h>
#include "../src/diag_link.h"
#include "mhd_control.h"

/* One MHD+ request per run, started by the plugin with the collector's
 * "--mhd <control>" arguments. Adapted from iDriveDeck's mhd_maps_worker.c
 * and exhaust_flap_worker.c (MIT, ID6 Apps contributors). The telemetry loop
 * stays read-only: only this explicit one-shot mode writes to the DME. */

/* The plugin acts on the complete record and needs no end of file, so the
 * link's bounded close after it does not delay the result. A short write
 * shows up in the plugin as a request without a reply. */
static int publish(unsigned control, unsigned status, unsigned nrc) {
    struct mhd_result result;
    memset(&result, 0, sizeof result);
    result.magic[0] = 'M'; result.magic[1] = 'H';
    result.control = (unsigned char)control;
    result.status = (unsigned char)status;
    result.nrc = (unsigned char)nrc;
    return write(1, &result, sizeof result) == (int)sizeof result;
}

static int engine_running(struct diag_link *link) {
    static const unsigned char rpm[] = {0x01, 0x0c}, rpm_reply[] = {0x41, 0x0c};
    unsigned char reply[8];
    unsigned negative, raw;
    int n = diag_link_request(link, 0x12, rpm, sizeof rpm, rpm_reply, sizeof rpm_reply,
                              reply, sizeof reply, 500, &negative);
    if (n != 4) return 0;
    raw = ((unsigned)reply[2] << 8) | reply[3];          /* quarter RPM */
    return raw > MHD_COOLING_MIN_RPM * 4u && raw <= 40000u;
}

int run_mhd(const struct diag_link_cfg *base, const char *argument) {
    struct diag_link link;
    struct diag_link_cfg cfg = *base;
    unsigned char request[8], prefix[3], reply[16];
    unsigned control, size, negative = 0, status;
    int n;
    /* A single digit; the target headers declare no strtoul. */
    if (argument[0] < '0' || argument[0] >= '0' + MHD_CONTROLS || argument[1]) {
        publish(MHD_CONTROLS, MHD_INVALID, 0);
        return 2;
    }
    control = (unsigned)(argument[0] - '0');
    size = mhd_request(control, 0, request, prefix);
    cfg.kind = DIAG_ONESHOT;
    cfg.dsi_name = "supralinkmhd";
    diag_link_signals();
    diag_link_init(&link, &cfg);
    if (!diag_link_reserve_oneshot(&link)) { publish(control, MHD_BUSY, 0); return 0; }
    if (!diag_link_up(&link)) {
        publish(control, MHD_NO_GATEWAY, 0);
        diag_link_close(&link);
        return 0;
    }
    if (mhd_controls[control].function == MHD_COOLING && mhd_controls[control].value &&
        !engine_running(&link)) {
        publish(control, MHD_ENGINE_OFF, 0);
        diag_link_close(&link);
        return 0;
    }
    n = diag_link_request(&link, 0x12, request, size, prefix, sizeof prefix,
                          reply, sizeof reply, MHD_TIMEOUT_MS, &negative);
    if (n == -2 && negative == 0x13 && (size = mhd_request(control, 1, request, prefix)) != 0)
        n = diag_link_request(&link, 0x12, request, size, prefix, sizeof prefix,
                              reply, sizeof reply, MHD_TIMEOUT_MS, &negative);
    status = n >= (int)sizeof prefix ? MHD_ACCEPTED : n == -2 ? MHD_REFUSED : MHD_NO_REPLY;
    publish(control, status, status == MHD_REFUSED ? negative : 0);
    diag_link_close(&link);
    return 0;
}
