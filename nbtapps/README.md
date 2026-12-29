# SupraLink in NBTApps

[NBTApps](https://github.com/tom-pryor/nbtapps) installs signed packages on the head unit from an Android phone.
This folder holds what SupraLink's package needs. The archive itself is built by `tools/package-nbtapps.py`.

| File | What it is |
| --- | --- |
| `manifest.json` | The package manifest. The build fills in `version` and `contents`. |
| `scripts/pre-install.sh` | Requires QNX. Refuses the install on a display the head unit reports as other than 1280 × 480, and while an older SupraLink is in BoostDeck's plugin folder. It does not check the iDrive software version or the framework libraries, so the package installs on any ID6 software. SupraLink is tested on NBTevo_T24081I only. |
| `scripts/pre-remove.sh` | Deletes the settings SupraLink keeps in its plugin folder when the package is removed. NBTApps does not run it for an upgrade. |
| `listing.json` | The catalogue entry for the pull request to [tom-pryor/nbtapps-packages](https://github.com/tom-pryor/nbtapps-packages). |

## What the package installs

The six dashboard files go to `${var_plugins}/SupraLink/`, which is `/var/opt/hmi/data/ID5/Plugins/SupraLink` on a
car, and iDrive restarts. SupraLink has its own plugin name and its own connector, 130, so it installs next to
BoostDeck (connector 100) and the other apps. The package needs NBTApps agent 1.6.0 or later, the first agent that
knows `${var_plugins}`.

The dashboard includes MHD+, bootmod3 and MG Flasher in the same six files. Fresh installations start in
Stock. Choose a platform on the head unit under **Options → Tuning options**. Upgrading or reinstalling
in place keeps the platform selection, preferences and MG Flasher profile. Removing the app deletes
those settings. Selecting Stock stops tuning communication and leaves the vehicle's tune unchanged.

The package requires no manual IP setup and writes no `gateway-ip.txt`. Auto tries MOST first.
If ENET is needed and the saved or default address fails, SupraLink searches automatically.
See [ENET readings](../docs/INSTALL.md#enet-readings) to check adapter power or retry from iDrive.
Discovery is temporary and still needs a parked-car check. [Tuning controls](../docs/TUNING.md)
use HSFZ independently and can search before a request if the initial connection fails.

## Build

```sh
python3 tools/package-nbtapps.py --version 0.2.0 --key path/to/supralink.key --note "What is new"
```

By default this runs `tools/build-native.sh` and checks the newly built payload in `build/native/SupraLink`. It writes
`build/nbtapps/com.github.kchan438.supralink-0.2.0.nbtpkg` and `build/nbtapps/nbtpkg-record.json`. It needs Python 3
with the `cryptography` module, and the network once to fetch `nbtpkg.py` from NBTApps at the pinned commit. Use `--payload PATH` to package an explicitly selected native build, including output from the QNX SDK. Without
`--key` the package is built and checked, but not signed.

`nbtpkg.py` is under the PolyForm Strict License. Do not add it to this repo.

## Release

1. Make the author key once, and keep `supralink.key` offline:
   `python3 nbtpkg.py keygen supralink` (from a checkout of tom-pryor/nbtapps, `headunit/tools`).
2. Build and sign the package as above, from the commit the release tag points at.
3. Attach both files from `build/nbtapps` to the GitHub release of that tag. The version in the file names has no
   leading `v`; the tag does.
4. For the first version, open a pull request in tom-pryor/nbtapps-packages that adds
   `packages/com.github.kchan438.supralink/` with `author.pub`, `listing.json` and
   `versions/<version>.json`, which is the `record` from `nbtpkg-record.json`. Name the connector 130 in the pull
   request. The plugin has no focus ids of its own.
5. Later versions: the catalogue's bot finds the release and proposes the version itself. A release that GitHub
   marks as a pre-release, or a version such as `0.2.0-beta.1`, becomes a pre-release in the catalogue.

## Before the first pull request

- For the parked T24081I test, extract the Windows ZIP built from this commit, run the installer for your PC's architecture and select **Bundled dashboard**. Save the compatibility report and transaction backup path. Check all five pages, live readings, Back, Options and fullscreen, plus stock BoostDeck if installed.
- Record the Windows test in the submission. Keep the listing marked as a pre-release pending an installation through the real NBTApps agent. The [catalogue review](https://github.com/tom-pryor/nbtapps-packages#how-a-package-gets-in) provides the official manifest signature used by the app and agent.
- Check the connector in `https://catalogue.nbtapps.com/v1/hmi-ids.json` again. 130 was free on 7 December 2026.
