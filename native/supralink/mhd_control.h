#ifndef SUPRALINK_MHD_CONTROL_H
#define SUPRALINK_MHD_CONTROL_H
/* MHD+ live controls on the DME (0x12), as used by iDriveDeck's MHD+ Suite
 * (https://github.com/inotbarnacle/iDriveDeck, MIT, ID6 Apps contributors) and
 * documented in idrive7-apps (apps/live_adjustments/tune.js at 9f0f68a):
 *
 *   map 1..4     2F 01 <map-1>  -> 6F 01 <map-1>  (confirmed on an MG1 DME)
 *   Max Cooling  2F 03 00 | 01  -> 6F 03 00 | 01  (ON only with the engine running)
 *
 * MHD keeps the active map at a ROM-dependent address, so it cannot be read
 * back: a request counts only when the DME echoes it. The exhaust flap is not
 * an MHD function. Like iDriveDeck it uses the stock DME actuator control
 * 2F 60FD, with the S55 data layout after NRC 13. Shared by the collector's
 * one-shot --mhd mode and the freestanding plugin: plain C, no libc. */

enum mhd_function { MHD_MAP = 1, MHD_FLAP = 2, MHD_COOLING = 3 };
enum mhd_status {
    MHD_ACCEPTED,       /* the DME echoed the request */
    MHD_REFUSED,        /* negative reply, nrc holds its code */
    MHD_NO_REPLY,       /* no matching reply in time */
    MHD_BUSY,           /* another worker held the diagnostic lease */
    MHD_NO_GATEWAY,     /* neither HSFZ nor the MOST tunnel came up */
    MHD_ENGINE_OFF,     /* Max Cooling ON without live engine speed */
    MHD_INVALID         /* unknown control */
};
enum { MHD_CONTROLS = 9, MHD_COOLING_MIN_RPM = 500, MHD_TIMEOUT_MS = 1600 };

struct mhd_control { unsigned char function, value; };
/* Index order is the plugin's tile and menu order. */
static const struct mhd_control mhd_controls[MHD_CONTROLS] = {
    {MHD_MAP, 0}, {MHD_MAP, 1}, {MHD_MAP, 2}, {MHD_MAP, 3},
    {MHD_COOLING, 0}, {MHD_COOLING, 1},
    {MHD_FLAP, 0}, {MHD_FLAP, 1}, {MHD_FLAP, 2},
};

/* One result record per worker run, written to the plugin's pipe. */
struct mhd_result {
    unsigned char magic[2];     /* 'M', 'H' */
    unsigned char control;      /* index into mhd_controls */
    unsigned char status;       /* enum mhd_status */
    unsigned char nrc;          /* negative response code for MHD_REFUSED */
    unsigned char reserved[3];
};

/* The request for one control and the reply prefix that acknowledges it.
 * s55 selects the four-byte flap adjustment. Returns the request length, or 0
 * when the control does not exist (or has no S55 form). */
static inline unsigned mhd_request(unsigned control, int s55, unsigned char request[8],
                                   unsigned char prefix[3]) {
    static const unsigned char flap[3][6] = {
        {0x2f, 0x60, 0xfd, 0x00},                    /* return control to the DME */
        {0x2f, 0x60, 0xfd, 0x03, 0x14, 0xfe},        /* short-term adjustment: open */
        {0x2f, 0x60, 0xfd, 0x03, 0x23, 0x28},        /* short-term adjustment: closed */
    };
    /* Stock S55 DME (ISTA flap actuator test): four data bytes, 1999 opens, E666 closes. */
    static const unsigned char flap_s55[2][8] = {
        {0x2f, 0x60, 0xfd, 0x03, 0x19, 0x99, 0x0a, 0xff},
        {0x2f, 0x60, 0xfd, 0x03, 0xe6, 0x66, 0x0a, 0xff},
    };
    unsigned i, n;
    const unsigned char *source;
    if (control >= MHD_CONTROLS) return 0;
    if (mhd_controls[control].function != MHD_FLAP) {
        if (s55) return 0;
        request[0] = 0x2f;
        request[1] = prefix[1] = mhd_controls[control].function;
        request[2] = prefix[2] = mhd_controls[control].value;
        prefix[0] = 0x6f;
        return 3;
    }
    if (s55 && !mhd_controls[control].value) return 0;
    source = s55 ? flap_s55[mhd_controls[control].value - 1] : flap[mhd_controls[control].value];
    n = s55 ? 8 : mhd_controls[control].value ? 6 : 4;
    for (i = 0; i < n; ++i) request[i] = source[i];
    prefix[0] = 0x6f; prefix[1] = 0x60; prefix[2] = 0xfd;
    return n;
}
#endif
