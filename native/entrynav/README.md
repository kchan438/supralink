# SupraLink on EntryNav2

This experimental Linux target tracks [#93](https://github.com/kchan438/supralink/issues/93). No GR Supra EntryNav2 firmware has been verified. The Windows and NBTApps release payloads still target NBT Evo. Do not install those packages on EntryNav2.

## What runs

The native **My Vehicle → SupraLink** state uses connector 130 and a 1280 × 480 display. It shows boost, RPM, AFR, oil pressure, engine oil and coolant temperatures, intake and outside air temperatures, and transmission temperature. Temperatures are in Celsius and pressures are in psi. The other dashboard pages, settings, warnings, full-screen renderer, tires and MOST transport remain outside this first build.

While visible, the plugin receives output from its own Linux worker through a private pipe. The worker uses the shared diagnostic lease and only reads DME data defined by [SupraLink's dashboard](../supralink/dashboard.h). The worker expects a saved gateway in `/var/local/data/EntryNavApps/gateway-ip.txt`. Without it the menu can still display CDS readings. Failed reads and expired samples become dashes, or show a labeled CDS value for RPM, coolant or oil. CDS reports changes and is reset on exit.

## Offline checks

Run `make -C native/entrynav check` from the repository root with a C99 compiler, a GNU C++98 compiler, Python 3 and Pillow. This checks 32-bit descriptor sizes, compiles the plugin as a host object and tests the collector with a loopback gateway. It never loads the vehicle frameworks.

## ARM build

Use the compatible ARMv7 hard-float Linux toolchain (GCC 4.7, glibc 2.15) and an authorized, private matching sysroot. Run `make -C native/entrynav arm SYSROOT=/absolute/path/to/sysroot`. The build links against `opt/hmi/lib/libAppFramework.A.so` and `libCoreFramework.A.so` in that sysroot. It stages the Linux files under `build/entrynav/armhf/SupraLink`. Keep system libraries and firmware outside Git. The development archive `build/entrynav/SupraLink-EntryNav2-bench.tar` includes the payload, licenses, checksums and framework hashes. It excludes firmware libraries and has no on-car installer. The Windows compatibility report can capture the corresponding hashes using the owner's existing authorized SSH session. It always stops before writes on Linux.

The build also produces `build/entrynav/test-load` outside the archive. On an isolated ARM bench with the matching libraries available, pass the path to the compiled `libSupraLink.so` as its only argument. It loads all dependencies and verifies the exported descriptor without starting the menu. This check needs the real runtime libraries.

Before deployment, match both framework hashes and the display, verify the ARM ABI and exported pluginAppInfo, and test package integrity, backup and recovery on a bench. Require existing authorized access. A parked test must confirm the menu launches, readings match independent observations, closing the menu releases the worker and the stock menu survives restart and removal. Record the build, firmware, panel, available signals and failures. Stop on unexpected behavior and use the verified backup to restore the prior state.

## Source and notices

The EntryNav2 SDK declarations, plugin factory, worker launch, diagnostic lease, Linux HSFZ transport and CDS fallback in `platform/` come from [iDriveDeck's EntryNav2 port](https://github.com/inotbarnacle/iDriveDeck/tree/06931b40211482b0e99132efbc12626d4975e34a/source/entrynav). The menu lifecycle and RHMI generator adapt its WarmDeck implementation. The transport uses an explicit gateway and the shared SupraLink scalar table. Keep the [MIT notice](../../LICENSE) and [upstream notices](../../licenses/idrive7-apps-LICENSE) with redistributions.
