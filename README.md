# SupraLink

> [!WARNING]
> **SupraLink is experimental, under active development, and still far from complete.** It’s designed specifically for the Toyota GR Supra and is confirmed working on **NBTevo_T24081I**. If you can install iDriveDeck on your head unit, you can likely install SupraLink too. Other Supra firmware versions still need verification.
>
> Before installing, check your exact firmware version and display, confirm what already occupies the BoostDeck slot, and make sure you know how to restore your existing setup. A failed installation could leave head-unit functions unavailable. Install, configure, and test only while parked.
>
> **Install and use SupraLink at your own risk.** SupraLink is provided “as is,” without warranty. See the [MIT license](LICENSE) for the full warranty disclaimer and limitation of liability.

SupraLink is a native six-page telemetry dashboard for the Toyota GR Supra with the NBTevo_T24081I head unit and 1280 × 480 display. It installs in the BoostDeck slot. Engine gauges prefer HSFZ, fail over to MOST after a sustained drop, and return to HSFZ on recovery. A separate factory Vehicle service supplies wheel pressure and temperature when diagnostic readings go stale. The pedal bars use local CDS signals.

## Windows installer

Download **SupraLink-Setup-Windows.exe** from [GitHub Releases](https://github.com/kchan438/supralink/releases). Run setup once, then open **SupraLink Installer** from Start. Choose a dashboard release and download it before going to the car. The app uses the Microsoft Edge WebView2 Evergreen Runtime on Windows x64 and ARM64. See the [installation guide](windows/README.md).

For a dashboard-only release, run `python tools/package-dashboard.py --payload build/native/BoostDeck` and attach `build/SupraLink-Dashboard.zip` to the GitHub release. The installed app discovers that asset and also supports the older Windows installer ZIPs. When updating the desktop app itself, use NSIS 3.11 or newer and run `python tools/package-windows.py --payload build/native/BoostDeck --release TAG --setup`. Download the pinned Go modules on the build machine before the offline packaging step with `go -C installer mod download`.

The [archived v0.7.18 installer](packages/SupraLink-Installer-v0.7.18-Windows.zip) predates the page-specific polling changes.

## Development

- [Native dashboard and telemetry](native/supralink/README.md) covers signal definitions, display behavior, fixtures, and artwork generation.
- Run `bash tools/test-host.sh` on Linux with GCC, G++, Python 3 and loopback access. This builds the host worker and exercises failover, recovery, tires, replay, dashboard and local CDS pedals.
- The local native build uses Ubuntu with Clang/LLD, Python with Pillow, a host C++ compiler and zlib development files. It runs the fullscreen renderer and footer focus tests against the freshly generated atlas. Windows packaging uses Go 1.27.3 or later in the 1.27 series with the modules from `installer/go.sum` cached locally. It verifies both Windows architectures and their embedded payloads before publishing the local ZIP.
- To compile fresh vehicle binaries using the NC-218 Clang/LLD recipe, set `STAGED_ROOT` to the staged T24081I runtime, and set `IDRIVE_QNX_CLANG` and `IDRIVE_QNX_LD` to the ARM-capable Clang and LLD executables. The local recipe reads `local-inputs/libc-imports.S` and the five QNX startup objects in `local-inputs/crt/`. Run `bash tools/build-native.sh`, then `python3 tools/package-windows.py --payload build/native/BoostDeck`. Framework libraries and QNX runtime inputs are local prerequisites.
- The QNX SDP 6.5 build is also available in `native/supralink/build.sh`. Copy the three includes from `assets/generated/` to the native output directory, stage `BoostDeck.xml` and `BoostDeck_ALL_Images.zip` under its `BoostDeck/` directory and set `SUPRALINK_VEHICLE_GATEWAY=installer` for a vehicle worker.

## Provenance

Full-screen native files and the EntryNav2 engine come from the [v0.7.18 Windows release](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.18). The optional HUD comes from [hud-gauges.zip at the release commit](https://github.com/inotbarnacle/iDriveDeck/blob/8567abaadd1305965b3ad39e3222575cd49c507d/packages/hud-gauges.zip). Its archive SHA-256 is `6f6fe3c67ac1d6994d978579d31e1c9eb326f4a62212f78d0dd3d4b6a0aed938`. The USB updater trusts the upstream key. SupraLink uses the desktop installation path for fork updates.

The native baseline comes from the local ID6 Apps worktree at `16119aa65fe3c8b0a0a7e71d80e000aac53efae1`, including its pending SupraLink changes. The Windows installer source comes from the local v0.7.6-based SupraLink kit. The original installer ZIP is preserved byte-for-byte. Upstream notices are in [LICENSE](LICENSE), [licenses](licenses/) and [windows/Licenses](windows/Licenses/).
