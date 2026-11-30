# SupraLink

SupraLink is a native five-page telemetry dashboard for the Toyota GR Supra with the NBTevo_T24081I head unit and 1280 × 480 display. It installs in the BoostDeck slot. Engine gauges prefer HSFZ, fail over to MOST after a sustained drop, and return to HSFZ on recovery. A separate factory Vehicle service supplies wheel pressure and temperature when diagnostic readings go stale. The pedal bars use local CDS signals.

## Windows installer

The verified x64 and ARM64 installer archive and its SHA-256 are in [packages](packages/). Extract the ZIP and run **Open SupraLink Installer.cmd**. See the [installation guide](windows/README.md). The imported build passed host simulations and embedded-payload checks. Physical T24081I validation is pending.

[Tire profiles](docs/TIRE_PROFILES.md) explains the pressure readout, temperature colors and how to contribute a preset.

The [public release plan](docs/superpowers/plans/2026-11-29-public-release.md) records the agreed dashboard scope, licensing work, tag-based release notes and vehicle checks.

## Development

- [Native dashboard and telemetry](native/supralink/README.md) covers signal definitions, display behavior, fixtures, and artwork generation.
- Run `bash tools/test-host.sh` on Linux with GCC, G++, Python 3 and loopback access. This builds the host worker and exercises failover, recovery, tires, replay, dashboard and local CDS pedals.
- Run `python3 tools/package-windows.py` on Linux with Go 1.27.3, a C compiler, and the modules from `installer/go.sum` available locally. The script builds both Windows architectures from the checked-in payload, runs installer tests and verifies each embedded file. Output goes under `build/`. Set `GO` to the compiler path if needed.
- To compile fresh vehicle binaries using the NC-218 Clang/LLD recipe, set `STAGED_ROOT` to the staged T24081I runtime, and set `IDRIVE_QNX_CLANG` and `IDRIVE_QNX_LD` to the ARM-capable Clang and LLD executables. The local recipe reads `local-inputs/libc-imports.S` and the five QNX startup objects in `local-inputs/crt/`. Run `bash tools/build-native.sh`, then `python3 tools/package-windows.py --payload build/native/BoostDeck`. Framework libraries and QNX runtime inputs are local prerequisites.
- The QNX SDP 6.5 build is also available in `native/supralink/build.sh`. Copy the three includes from `assets/generated/` to the native output directory, stage `BoostDeck.xml` and `BoostDeck_ALL_Images.zip` under its `BoostDeck/` directory and set `SUPRALINK_VEHICLE_GATEWAY=installer` for a vehicle worker.

## Provenance

The native baseline comes from the local ID6 Apps worktree at `16119aa65fe3c8b0a0a7e71d80e000aac53efae1`, including its pending SupraLink changes. The Windows installer source comes from the local v0.7.6-based SupraLink kit. The original installer ZIP is preserved byte-for-byte. Upstream notices are in [LICENSE](LICENSE), [licenses](licenses/) and [windows/Licenses](windows/Licenses/).
