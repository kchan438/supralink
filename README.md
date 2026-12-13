# SupraLink

**[Download the SupraLink Windows installer from GitHub Releases](https://github.com/kchan438/supralink/releases)**

> [!WARNING]
> **SupraLink is experimental, under active development, and still far from complete.** It’s designed specifically for the Toyota GR Supra and is confirmed working on **NBTevo_T24081I**. If you can install iDriveDeck on your head unit, you can likely install SupraLink too. Other Supra firmware versions still need verification. The installer and the NBTApps package install SupraLink on any NBT Evo iDrive 6 software with a 1280 × 480 display.
>
> Before installing, check your exact firmware version and display, and make sure you know how to restore your existing setup. A failed installation could leave head-unit functions unavailable. Install, configure, and test only while parked.
>
> **Install and use SupraLink at your own risk.** SupraLink is provided “as is,” without warranty. See the [MIT license](LICENSE) for the full warranty disclaimer and limitation of liability.

SupraLink is a native five-page telemetry dashboard for the Toyota GR Supra with an NBT Evo iDrive 6 head unit and 1280 × 480 display, tested on NBTevo_T24081I. It has its own plugin folder, `SupraLink`, and connector 130, so it installs next to BoostDeck and the other iDriveDeck apps instead of replacing one. Engine gauges default to MOST with Ethernet fallback. Choose Auto, MOST only or ENET only under **Options → Developers options → Diagnostic connection**. A separate factory Vehicle service supplies wheel pressure and temperature when diagnostic readings go stale. The pedal bars use local CDS signals.

## Where to find SupraLink in iDrive 6

After installation, select **My Vehicle → SupraLink** to open the dashboard.

## B58 diagnostic catalog and Windows scanner

[Browse all 578 DME requests](docs/diagnostics/README.md) from three parked GR Supra scans. Both MOST runs returned 429 positive replies. HSFZ returned 380 positives and 124 negative replies, all consistent with MOST. The remaining 74 HSFZ requests timed out. The catalog includes decoded samples, raw replies in a searchable offline report, and a spreadsheet-friendly export.

[Run your own check on Windows](docs/SCANNER.md) with the standalone scanner. It exports Excel and JSONL for MOST or HSFZ, one transport per run. The offline demo works without a car.

## Dashboard screenshots

The five pages appear in footer order below. All show simulated telemetry. Overview was captured in the iDrive emulator. The four detail pages were captured from SupraLink's fullscreen renderer.

### Overview

![Boost dial, pedal bars, air-fuel ratio, oil pressure, temperatures and readings for all four tires](docs/screenshots/overview.png)

### Oil & Cooling

![Oil pressure and its margin above the calculated minimum, alongside coolant temperature, radiator fan request and turbo pump speed](docs/screenshots/oil-and-cooling.png)

### Intake

![Intake air at 148 °F and outside air at 72 °F, with a 76 °F difference and 14.2 PSI of manifold pressure](docs/screenshots/intake.png)

### Ignition

![Ignition angles for all six cylinders, with each cylinder's deviation from the median and overall engine timing](docs/screenshots/ignition.png)

### G-meter

![Lateral and longitudinal acceleration on a G-meter plot, alongside oil pressure and engine speed for the last completed turn](docs/screenshots/g-meter.png)

## Windows installer

Download **SupraLink-Setup-Windows.exe** from [GitHub Releases](https://github.com/kchan438/supralink/releases). Run setup once, then open **SupraLink Installer** from Start. Choose a dashboard release and download it before going to the car. The app uses the Microsoft Edge WebView2 Evergreen Runtime on Windows x64 and ARM64. Follow the [installation guide](windows/README.md), including the [parked compatibility check](windows/README.md#check-compatibility-before-installing), before installing on the car.

For a dashboard-only release, run `python tools/package-dashboard.py --payload build/native/SupraLink` and attach `build/SupraLink-Dashboard.zip` to the GitHub release. The installed app discovers that asset and also supports the older Windows installer ZIPs. When updating the desktop app itself, use NSIS 3.11 or newer and run `python tools/package-windows.py --payload build/native/SupraLink --release TAG --setup`. Download the pinned Go modules on the build machine before the offline packaging step with `go -C installer mod download`.

## NBTApps

SupraLink can also be installed from the [NBTApps](https://github.com/tom-pryor/nbtapps) phone app. `python3 tools/package-nbtapps.py --version VERSION --key KEY` builds the signed package and its catalogue record from `installer/payload/SupraLink`. Like the Windows installer, the package installs on any ID6 software with a 1280 × 480 display. [nbtapps/README.md](nbtapps/README.md) covers the package, its checks on the head unit and the release steps.

## Development

- [Native dashboard and telemetry](native/supralink/README.md) covers signal definitions, display behavior, fixtures, and artwork generation.
- Run `bash tools/test-host.sh` on Linux with GCC, G++, Python 3 with Pillow, zlib development files and loopback access. This builds the host worker and exercises failover, recovery, tires, replay, local CDS pedals and both dashboard renderers.
- The local native build uses Ubuntu with Clang/LLD, Python with Pillow, a host C++ compiler and zlib development files. It runs the fullscreen renderer and footer focus tests against the freshly generated atlas. Windows packaging uses Go 1.27.3 or later in the 1.27 series with the modules from `installer/go.sum` cached locally. It verifies both Windows architectures and their embedded payloads before publishing the local ZIP.
- To compile fresh vehicle binaries with Clang/LLD, set `STAGED_ROOT` to the staged T24081I runtime, and set `IDRIVE_QNX_CLANG` and `IDRIVE_QNX_LD` to the ARM-capable Clang and LLD executables. The local recipe reads `local-inputs/libc-imports.S` and the five QNX startup objects in `local-inputs/crt/`. Run `bash tools/build-native.sh`, then `python3 tools/package-windows.py --payload build/native/SupraLink`. Framework libraries and QNX runtime inputs are local prerequisites.
- The QNX SDP 6.5 build is also available in `native/supralink/build.sh`. Stage `SupraLink.xml` and `SupraLink_ALL_Images.zip` under the output directory's `SupraLink/` folder and set `SUPRALINK_VEHICLE_GATEWAY=installer` for a vehicle worker. The compiler takes generated headers from the output directory first and uses the checked-in headers under `assets/generated/` for the remaining artwork and profiles.

## Credits and licenses

SupraLink builds on ID6 Apps and iDriveDeck. Some native components in this repository came from the [iDriveDeck v0.7.18 Windows release](https://github.com/inotbarnacle/iDriveDeck/releases/tag/installer-v0.7.18). See the [project license](LICENSE), [upstream licenses](licenses/), and [Windows third-party notices](windows/Licenses/).
