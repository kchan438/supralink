# Tuning options in ID6

These captures predate automatic tuning routing and [read-only MG Flasher slots](../../TUNING.md#mg-flasher-slot-validation). The ENET-only labels, map shortcut and failure messages reflect the earlier build. See [current routing](../../TUNING.md#automatic-routing).

These are offline emulator captures from the local [#87](https://github.com/kchan438/supralink/issues/87) integration with [#88](https://github.com/kchan438/supralink/pull/88). No compatible vehicle or live tune was involved. A white focus box can cover the adjacent icon in IDEmu. The blue highlight and page number show the active tab.

| Stock · five tabs | MHD+ · six tabs |
| --- | --- |
| ![Stock overview](stock.png) | ![MHD+ controls](mhd.png) |
| **bootmod3** | **MG Flasher** |
| ![bootmod3 controls](bootmod3.png) | ![MG Flasher controls](mg-flasher.png) |

The route caption records the last explicit request. Selecting a platform does not probe the vehicle. [Missing HSFZ](hsfz-unavailable.png) persists on the tuning page. [Missing MG Flasher profile](profile-required.png) blocks the action locally. [Head unit stats](stats.png) remains last when enabled. [Switching to Stock](stock-with-stats.png) from the tuning tab returns to G Meter and removes the route caption.

## Fullscreen

The IDEmu guest continued to show the standard window after enabling fullscreen. A separate isolated QNX software emulator displayed the fullscreen surface using the same six plugin files. These captures check rendering and navigation only. Swiping from the tuning tiles reached G Meter, and selecting Stock on MG Flasher returned to the five-tab layout.

| Stock | MHD+ |
| --- | --- |
| ![Stock fullscreen](stock-fullscreen.png) | ![MHD+ fullscreen](mhd-fullscreen.png) |
| **bootmod3** | **MG Flasher** |
| ![bootmod3 fullscreen](bootmod3-fullscreen.png) | ![MG Flasher fullscreen](mg-flasher-fullscreen.png) |

## Local validation

- The host run stopped at two older MG Flasher test expectations that preserved cooling after a lost gateway. Updated those expectations to require clearing the other toggles. Re-ran the menu, session, view, renderer and remaining host checks successfully. The separate discovery, handoff and 35 tuning worker checks passed again.
- The host fixtures cover discovery, lease contention, telemetry recovery, refusals, lost replies, stale results and cancellation. In the discovery test a missing write reply produced one recorded write and no fallback. Two distinct gateway replies produced none.
- The original combined menu failed its unique ID check. Moving the gateway help preview to IDs 5400–5407 preserves the bootmod3 controls. The generated XML has no duplicate IDs. The largest state has 54 components, below the ID6 limit of 60.
- Back originally skipped Options. Registering Tuning options with the same focus handler as Developers options restored the overlay in the 1280 × 480 guest. One separate cold boot logged HMI exit 138 before opening the plugin. Its cause is unknown.
- Earlier 1440 × 540 checks with simulated MOST showed live readings after the HSFZ failure. The final 1280 × 480 IDEmu captures above use diagnostics disabled. The guest had no ENET gateway.
- Grouped synthetic p95 change intervals were 28 ms for boost, RPM and oil pressure on Home and 21 ms for RPM and oil pressure on Oil. These intervals come from the loopback fixture. They do not measure screen latency or physical KOMBI timing.
- Packaging and related tests passed (49 plus one simulator test). All 12 mocked browser tests passed. The Windows Go run reported 51 top-level passes and 13 platform skips. Linux ran 63 top-level tests without skips.
- Linux installer fixtures cover fresh defaults, upgrade, legacy preferences and in-place reinstall. Windows x64 and arm64 embedded files matched the build. NBTApps package and hook checks used an unsigned local archive. Actual Agent installation and persistence across ignition cycles remain unverified.

## Size comparison

Local test packages used the same tools and version label for both builds. Values are bytes. The Windows installed figures exclude the uninstaller.

| Artifact | Main at 948d32e | Tuning | Change |
| --- | ---: | ---: | ---: |
| Windows ZIP | 17,354,911 | 18,511,591 | +1,156,680 |
| Windows setup | 14,502,016 | 15,225,694 | +723,678 |
| NBTApps unsigned | 929,632 | 1,315,190 | +385,558 |
| Shared plugin files | 1,753,101 | 2,283,626 | +530,525 |
| Portable Windows unpacked | 32,366,797 | 33,958,698 | +1,591,901 |
| Windows installed x64 (excluding uninstaller) | 15,887,991 | 16,418,423 | +530,432 |
| Windows installed arm64 (excluding uninstaller) | 14,726,263 | 15,257,207 | +530,944 |

## Parked validation still required

Record vehicle, head-unit firmware, DME software, exact platform version, enabled features and populated slots separately. Confirm the gateway route, adapters and competing-reader handoff first. Check that Stock and selection stay silent, then verify each supported action and its actual result independently in the platform software. Record refusal and timeout behavior, telemetry recovery, preference retention after restart, UI focus, touch bounds and display layout. Treat uncertain outcomes as unresolved. Do not repeat a write to find out whether it worked.

See [platform limits and credits](../../TUNING.md) and the [original PR previews](../tuning-page/).
