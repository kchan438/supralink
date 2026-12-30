# Tuning options

**Experimental. No platform has been verified on a compatible parked vehicle in this integration.** Use Stock unless you have confirmed the exact tune, software and required features. These controls do not install a tune.

The Windows and NBTApps packages contain all three platforms. Open **Options → Tuning options** to select one. Only that platform expands. Its tab appears after G Meter, before optional Head unit stats. Highlight a feature for its requirements. **Lock dashboard tiles** blocks taps on that platform's tiles. The controls under Options remain available.

## What communicates with the vehicle

- Selecting a platform, opening a tab, changing a tile lock or choosing a DME profile changes local state only. Stock stops tuning traffic and hides the tab. It does not undo changes already made to the vehicle.
- **Read current map** on bootmod3 runs CustomROM identification, which can clear and define a temporary diagnostic identifier, then reads the map. **Refresh current settings** on MG Flasher reads the settings for the selected profile.
- **A tile tap or a feature choice under Options can write to the vehicle immediately.** A swipe changes pages. Wait for the result before making another selection. There is no command queue, replay on startup or automatic write retry.
- **The app chooses the route automatically.** It tries ENET (HSFZ) first. If no TCP connection opens, eligible controls can use the head unit’s MOST tunnel. MOST tuning is experimental. The dashboard’s diagnostic connection preference only affects telemetry.
- **Auto on demand** means the platform is selected and no connection has been tested yet. The tuning page shows the last explicit request’s outcome. Changing platform or DME profile clears it. Stock hides it.
- The diagnostic lease can briefly pause telemetry. Leaving the requesting screen cancels unsent work. An already transmitted request cannot be recalled. After a timeout, loss of connection or unknown outcome, verify the actual state in the platform's own software before another action. A refused request is not an acknowledgment.

## Automatic routing

| Request | When ENET cannot connect |
| --- | --- |
| MHD+ maps, Max Cooling and exhaust flap | Try MOST |
| bootmod3 current map, map change, Active Sound and exhaust flap | Try MOST with the same CustomROM checks |
| bootmod3 burble presets, including Off | Stop before identification. The complete preset exceeds the 16-byte tunnel limit. |
| MG Flasher map and burble changes | Block locally before opening either route, including slot 0 and Off |
| MG Flasher refresh and other controls | Try MOST with the selected profile and the same checks and readback |

Each request holds one diagnostic lease. The installed worker tries the configured or default gateway, then [link-local discovery](https://github.com/kchan438/supralink/pull/88) after a failed connection. Multiple matching gateways stop the request. A busy lease, invalid selection or cancellation does not enable fallback.

Once a socket connects or the tunnel opens, identification, commands and readback stay on that route. **A refusal, disconnect, timeout or uncertain result never sends the action again on another route.** If neither route opens, no tuning command is sent. [Search for gateway](INSTALL.md#enet-readings) checks the dashboard’s Ethernet path only.

The MOST path uses the head unit’s internal diagnostic tunnel. A tune can support steering-wheel switching without an external adapter even if the head unit cannot perform the same operation. Working gauges alone do not establish that a particular tuning command will be accepted.

## Platform limits

| Platform | Controls and prerequisites | What a result means |
| --- | --- | --- |
| MHD+ | Maps 1–4, Max Cooling and exhaust flap. Turning cooling on requires a valid running-engine RPM reply. The flap uses the stock DME actuator. | The highlighted map is the last one acknowledged in this session. MHD+ does not report the current map here. |
| bootmod3 | Maps 1–4, exhaust flap, Active Sound and burble presets. Each request requires a recognized CustomROM profile. Burbles also require matching profile data. | Maps and burbles use readback. Flap and Active Sound show the DME acknowledgment. A burble change has several steps and can be partially applied if interrupted. |
| MG Flasher | The original target was Custom Code 7.3–7.3.4. Match the profile to the A2L prefix or disable live controls. Maps and burbles are read-only. Max Cooling, exhaust flap, antilag RPM, valet and ethanol override require the corresponding calibration. Radiator flap requires Gen 2. | Selecting a profile does not detect the installed version. A plausible current value is only a precondition. The worker verifies the active identifier and value after a change. Individual features remain unverified by version. |

### MG Flasher slot validation

Use **Refresh current settings** to read the map and burble selection. The dashboard shows the last reading. Tapping a map tile does nothing, including on the highlighted slot. The Options indicators return to their last reading after a selection. Use MG Flasher to change slots. Other controls remain live, including tapping a lit flap position to request normal control.

[Live Control](https://chat.mgflasher.com/articles/1744470030) checks feature enablement and slot data. For switchable maps 1–4 it requires both map and slot enablement, valid pump-fuel data, and valid FF1 and applicable FF2 data when blending is enabled. [MG Flasher's validity tool](https://chat.mgflasher.com/articles/1743978510) exempts the base map in slot 0 from the data check. That exemption cannot establish which tune is installed or whether a switch is appropriate.

The [published validity parameters](https://chat.mgflasher.com/articles/1136787492) name the checks. We have no verified locations for the required flags for either supported DME profile. A readable current setting or a saved profile cannot establish a requested slot's validity. Until those mappings are verified, the collector rejects all map and burble selections before acquiring the diagnostic lease. This includes map 0 and every burble preset.

## What the evidence covers

The route order follows [iDriveDeck’s NBT Evo workers](https://github.com/inotbarnacle/iDriveDeck/tree/06931b4/source/native/src/workers). Its [MOST notes](https://github.com/inotbarnacle/iDriveDeck/blob/06931b4/source/docs/MOST.md#status) distinguish vehicle reads from untested control requests. Neither the vendor references below nor [#58’s emulator results](https://github.com/kchan438/supralink/pull/58) establish working MOST writes on an A90 GR Supra with NBT Evo ID6 T24081I.

- [MHD B58](https://mhdtuning.com/products/mhd-super-license-for-b58) describes map switching and Max Cooling. The worker does not identify the installed MHD version. An RPM check does not establish that MHD+ is installed.
- [bootmod3 CustomROM](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521) allows fewer than four enabled slots. Matching a ROM profile does not prove that every displayed map is populated.
- [MG Flasher's connection guide](https://chat.mgflasher.com/articles/24674327) describes ENET. Its app supports a wider version range than the original worker target. Confirm the profile and feature in MG Flasher before using any live controls.

## Persistence and validation

[Earlier emulator previews and package sizes](previews/tuning-options/README.md)

A fresh install defaults to Stock. Upgrades and in-place reinstalls retain the legacy four-byte little-endian `tuning-suite` word (0 Stock, 1 MHD+, 2 bootmod3, 3 MG Flasher) and the exact `mg-flasher-profile` text. Missing or invalid selections fall back to Stock. The `tuning-preferences` word holds independent tile locks in bits 0–2. No file stores a pending command. Explicit uninstall can remove settings.

The host suite uses fake DME replies and loopback gateway contention. It checks platform selection, refusal, timeout, uncertain results, cancellation, disabled features, automatic routing, the ENET-only burble exception and telemetry recovery. Emulator captures demonstrate the interface only. Windows install tests use a local transaction fixture. NBTApps tests exercise the manifest and hooks, without installing through a real agent.

### Parked validation still required

Record head-unit firmware, SupraLink revision, tune and software version, adapter state, observed route, result and telemetry recovery separately for each platform. Keep simulation results separate from vehicle observations.

1. With the vehicle parked, start in Stock. Verify normal readings. Selecting a platform and visiting its page should leave the route on demand with no tuning traffic.
2. Check dashboard readings with and without the adapter. Record which routes actually work. A dashboard route is independent of the tuning route.
3. For MG Flasher, compare refreshed map and burble values with the vendor app. Confirm slot selections stay read-only. Treat live controls as a separate owner-authorized test on a compatible tune. Even bootmod3 identification can alter a temporary diagnostic identifier. Before claiming support, require independent confirmation in the tuner’s software and normal telemetry after the worker exits. Check preferences after restarting.
4. Stop on an unexpected or uncertain result. Check the actual vehicle state before further actions. Return to Stock to disable tuning traffic. This does not restore previous vehicle settings. Keep disconnect and timeout injection in the simulator.

## Source and credits

Ajdin Hakic contributed the UI, artwork, workers and tests in [PR #58](https://github.com/kchan438/supralink/pull/58), including [4532950](https://github.com/kchan438/supralink/commit/4532950), [78ce71b](https://github.com/kchan438/supralink/commit/78ce71b) and [41c69c4](https://github.com/kchan438/supralink/commit/41c69c4). The [original previews](previews/tuning-page/) from [30af1ff](https://github.com/kchan438/supralink/commit/30af1ff) show the earlier installer selector and menu layout. The in-car picker replaces that selector.

The workers and profiles derive from [iDriveDeck at 9c947a5](https://github.com/inotbarnacle/iDriveDeck/tree/9c947a5). See the [ID6 Apps contributors' MIT license](../windows/Licenses/ID6Apps.txt), [additional upstream notices](../licenses/) and [project license](../LICENSE).
