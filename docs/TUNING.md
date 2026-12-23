# Tuning options

**Experimental. No platform has been verified on a compatible parked vehicle in this integration.** Use Stock unless you have confirmed the exact tune, software and required features. These controls do not install a tune.

The Windows and NBTApps packages contain all three platforms. Open **Options → Tuning options** to select one. Only that platform expands. Its tab appears after G Meter, before optional Head unit stats. Highlight a feature for its requirements. **Lock dashboard tiles** blocks taps on that platform's tiles. The controls under Options remain available.

## What communicates with the vehicle

- Selecting a platform, opening a tab, changing a tile lock or choosing a DME profile changes local state only. Stock stops tuning traffic and hides the tab. It does not undo changes already made to the vehicle.
- **Read current map** on bootmod3 runs CustomROM identification, which can clear and define a temporary diagnostic identifier, then reads the map. **Refresh current settings** on MG Flasher reads the settings for the selected profile.
- **A tile tap or a feature choice under Options can write to the vehicle immediately.** A swipe changes pages. Wait for the result before making another selection. There is no command queue, replay on startup or automatic write retry.
- All tuning requests use ENET (HSFZ), including bootmod3 burbles. The dashboard can keep using MOST. Its five-second ENET outage notice is independent of the tuning page.
- **HSFZ on demand** means the platform is selected and no connection has been tested yet. The tuning page keeps the outcome of the last explicit request across page changes. It is not a continuous connection monitor. Changing platform or DME profile clears it. Stock hides it.
- Each worker acquires the diagnostic lease and tries the configured or default address. If TCP cannot connect, the installed worker uses [#88 discovery](https://github.com/kchan438/supralink/pull/88) before sending any diagnostic request. Only one distinct matching gateway is eligible. Ambiguous discovery stops the request. The address remains temporary. No transport switch, discovery or retry follows a missing diagnostic reply.
- If HSFZ is unavailable, check adapter power and the gateway address. [Search for gateway](INSTALL.md#enet-readings) checks the dashboard route. A search result does not establish tune compatibility or trigger a tuning request.
- The diagnostic lease can briefly pause telemetry. Leaving the requesting screen cancels unsent work. An already transmitted request cannot be recalled. After a timeout, loss of connection or unknown outcome, verify the actual state in the platform's own software before another action. A refused request is not an acknowledgment.

## Platform limits

| Platform | Controls and prerequisites | What a result means |
| --- | --- | --- |
| MHD+ | Maps 1–4, Max Cooling and exhaust flap. Turning cooling on requires a valid running-engine RPM reply. The flap uses the stock DME actuator. | The highlighted map is the last one acknowledged in this session. MHD+ does not report the current map here. |
| bootmod3 | Maps 1–4, exhaust flap, Active Sound and burble presets. Each request requires a recognized CustomROM profile. Burbles also require matching profile data. | Maps and burbles use readback. Flap and Active Sound show the DME acknowledgment. A burble change has several steps and can be partially applied if interrupted. |
| MG Flasher | The original target was Custom Code 7.3–7.3.4. Match the profile to the A2L prefix or disable live controls. Maps 1–4, slot 0, Max Cooling, exhaust flap, burbles, antilag RPM, valet and ethanol override require the corresponding calibration. Radiator flap requires Gen 2. | Selecting a profile does not detect the installed version. A plausible current value is only a precondition. The worker verifies the active identifier and value after a change. Individual features remain unverified by version. |

On MG Flasher, tapping the lit map requests slot 0. Tapping a lit flap position requests normal control. The map and flap tiles reflect only the last reported or accepted state. They do not track changes from other apps continuously.

## What the evidence covers

Reviewed for the A90 GR Supra with NBT Evo ID6 T24081I on 2026-12-23. The vendor references describe features in their own products. None reviewed documents a feature-specific MOST tuning route for this head unit. The original [#58 notes](https://github.com/kchan438/supralink/pull/58) describe a pre-command MOST fallback for some upstream MHD+ and bootmod3 actions, an emulated MHD+ response and simulated worker replies. Those observations do not establish support on the Supra. A future route would need feature-specific evidence, an explicit route indication before dispatch and the same protection against replay.

- [MHD B58](https://mhdtuning.com/products/mhd-super-license-for-b58) describes map switching and Max Cooling. The worker does not identify the installed MHD version. An RPM check does not establish that MHD+ is installed.
- [bootmod3 CustomROM](https://bootmod3.atlassian.net/wiki/spaces/BCS/pages/1962475521) allows fewer than four enabled slots. Matching a ROM profile does not prove that every displayed map is populated.
- [MG Flasher Live Control](https://chat.mgflasher.com/articles/1744470030) describes ENET and checks for enabled features and valid slot data. The vendor app supports a wider version range than the original worker target. SupraLink does not reproduce the vendor's complete slot validation or automatically identify the Custom Code version. Confirm the profile, feature and slot in MG Flasher before use. A valid current reading does not establish that the requested slot is safe to select.

## Persistence and validation

[Current emulator previews and package sizes](previews/tuning-options/README.md)

A fresh install defaults to Stock. Upgrades and in-place reinstalls retain the legacy four-byte little-endian `tuning-suite` word (0 Stock, 1 MHD+, 2 bootmod3, 3 MG Flasher) and the exact `mg-flasher-profile` text. Missing or invalid selections fall back to Stock. The `tuning-preferences` word holds independent tile locks in bits 0–2. No file stores a pending command. Explicit uninstall can remove settings.

The host suite uses fake DME replies and loopback gateway contention. It checks platform selection, refusal, timeout, uncertain results, cancellation, disabled features, HSFZ-only routing and telemetry recovery. Emulator captures demonstrate the interface only. Windows install tests use a local transaction fixture. NBTApps tests exercise the manifest and hooks, without installing through a real agent.

Before claiming support, record the parked vehicle's software and platform versions separately for each integration, then record observed readbacks, refusals, disabled features, post-request telemetry and settings after restart. Track results in [#87](https://github.com/kchan438/supralink/issues/87) and [#33](https://github.com/kchan438/supralink/issues/33).

## Source and credits

Ajdin Hakic contributed the UI, artwork, workers and tests in [PR #58](https://github.com/kchan438/supralink/pull/58), including [4532950](https://github.com/kchan438/supralink/commit/4532950), [78ce71b](https://github.com/kchan438/supralink/commit/78ce71b) and [41c69c4](https://github.com/kchan438/supralink/commit/41c69c4). The [original previews](previews/tuning-page/) from [30af1ff](https://github.com/kchan438/supralink/commit/30af1ff) show the earlier installer selector and menu layout. The in-car picker replaces that selector. The adapted workers use HSFZ only.

The workers and profiles derive from [iDriveDeck at 9c947a5](https://github.com/inotbarnacle/iDriveDeck/tree/9c947a5). See the [ID6 Apps contributors' MIT license](../windows/Licenses/ID6Apps.txt), [additional upstream notices](../licenses/) and [project license](../LICENSE).
