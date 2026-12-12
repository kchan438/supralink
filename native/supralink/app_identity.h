#ifndef SUPRALINK_APP_IDENTITY_H
#define SUPRALINK_APP_IDENTITY_H
/* SupraLink has its own plugin folder, library and connector (130 in
 * native/plugin/SupraLink.manifest), so it installs next to BoostDeck
 * instead of replacing it. Every path the plugin and its worker use on the
 * head unit starts here. */
#define SUPRALINK_APP_DIR "/var/opt/hmi/data/ID5/Plugins/SupraLink/"
#define SUPRALINK_COLLECTOR "supralink-collector-qnx"
#endif
