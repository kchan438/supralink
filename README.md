# SupraLink

SupraLink is a native five-page telemetry dashboard for the Toyota GR Supra with the NBTevo_T24081I head unit and 1280 Ã— 480 display. It installs in the BoostDeck slot. Engine gauges prefer HSFZ, fail over to MOST after a sustained drop, and return to HSFZ on recovery. A separate factory Vehicle service supplies wheel pressure and temperature when diagnostic readings go stale. The pedal bars use local CDS signals.

## Windows installer

The new Windows build targets the SupraLink dashboard on T24081I. Its full-screen view shares the five dashboard pages and telemetry collector. The previous [v0.7.18 installer](packages/SupraLink-Installer-v0.7.18-Windows.zip) predates this change. See the [installation guide](windows/README.md).

## Development

- [Native dashboard and telemetry](native/supralink/README.md) covers signal definitions, display behavior, fixtures, and artwork generation.
- Run `bash tools/test-host.sh` on Linux with GCC, G++, Python 3 and loopback access. This builds the host worker and exercises failover, recovery, tires, replay, dashboard and local CDS pedals.
- Packaging requires Go 1.27.3 or later in the 1.27 series, the modules in `installer/go.sum`, and fresh native binaries. Native asset generation uses Python 3 with Pillow.
- To compile fresh vehicle binaries using the NC-218 Clang/LLD recipe, set `STAGED_ROOT` to the staged T24081I runtime, and set `IDRIVE_QNX_CLANG` and `IDRIVE_QNX_LD` to the ARM-capable Clang and LLD executables. The local recipe reads `local-inputs/libc-imports.S` and the five QNX startup objects in `local-inputs/crt/`. Run `bash tools/build-native.sh`, then `python3 tools/package-windows.py --payload build/native/BoostDeck`. Framework libraries and QNX runtime inputs are local prerequisites.
- The QNX SDP 6.5 build is also available in `native/supralink/build.sh`. Copy the three includes from `assets/generated/` to the native output directory, stage `BoostDeck.xml` and `BoostDeck_ALL_Images.zip` under its `BoostDeck/` directory and set `SUPRALINK_VEHICLE_GATEWAY=installer` for a vehicle worker.

## Provenance

Full-screen native files and the EntryNav2 engine come from the [v0.7.18 Windows release](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.18). The optional HUD comes from [hud-gauges.zip at the release commit](https://github.com/inotbarnacle/iDriveDeck/blob/8567abaadd1305965b3ad39e3222575cd49c507d/packages/hud-gauges.zip). Its archive SHA-256 is `6f6fe3c67ac1d6994d978579d31e1c9eb326f4a62212f78d0dd3d4b6a0aed938`. The USB updater trusts the upstream key. SupraLink uses the desktop installation path for fork updates.

The native baseline comes from the local ID6 Apps worktree at `16119aa65fe3c8b0a0a7e71d80e000aac53efae1`, including its pending SupraLink changes. The Windows installer source comes from the local v0.7.6-based SupraLink kit. The original installer ZIP is preserved byte-for-byte. Upstream notices are in [LICENSE](LICENSE), [licenses](licenses/) and [windows/Licenses](windows/Licenses/).
