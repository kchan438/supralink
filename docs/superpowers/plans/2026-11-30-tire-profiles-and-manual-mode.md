# Manual tire temperature settings for iDrive

**Goal** Add Manual to **Options → Tire profile** alongside Michelin Pilot Super Sport, Michelin Pilot Sport 4 S, and Bridgestone Potenza RE-71RZ. An owner can set three TPMS sensor temperature thresholds for all four wheels. This milestone covers the temperature editor from [issue #2](https://github.com/kchan438/supralink/issues/2).

## 1. Preview the controls and agree on boundary behavior

The [profile picker](previews/tire-profile.png) and [Manual editor](previews/manual-temperatures.png) show the proposed screens at 1280 × 480. The interactive browser preview uses the T24081I firmware font and the controller graphic from a Toyota J29 emulator menu capture. Browser checks exercised 1°F adjustments, Back, invalid ordering, Save and reload. The native implementation and parked-car checks are pending.

- [ ] Reuse the native ID6 list menu. Show three editable rows with a persistent °F unit, followed by **Save**. Selecting a row with the controller opens its value for adjustment in 1°F steps. Pressing the controller accepts the field into the draft. Back from the editor cancels the draft.
- [ ] Present the numbers as owner display preferences for factory TPMS sensor readings. Use **80 / 100 / 145°F** as illustrative Manual values in the preview. Keep factory preset IDs, thresholds and colors as defined in `native/supralink/tire_temperature_profiles.json` and the existing renderer.

| Field | Preview value | Proposed Manual color rule |
| --- | --- | --- |
| Cold threshold | 80°F | At or below 80°F, show cold in blue. Above 80°F and below 100°F, show warming in pale blue. |
| Warm threshold | 100°F | From 100°F up to but excluding 145°F, show warm in green. |
| Hot threshold | 145°F | At or above 145°F, show hot in red. |

## 2. Add the native editor and save the selection

- [ ] In `native/supralink/resources.py`, generate the Manual entry and editor with unique actions and models. Leave the three catalog-driven preset buttons in their existing order. Regenerate the tracked HMI XML.
- [ ] In `native/supralink/plugin.cpp`, initialize a draft from the last completed Manual setup. On first use, identify any prefilled values as editable starting values. Keep the active dashboard profile until the owner selects Save.
- [ ] Require three finite values in strictly increasing order. A failed validation or write keeps the editor open and identifies the problem. Cancel, Back, or closing the app discards the draft.
- [ ] Extend the existing local preference reader to accept both the single tire ID from older installations and a versioned record with the active selection and last saved Manual thresholds. Write the new record with the existing temporary-file/rename pattern. Keep Manual values available after selecting a built-in preset and restarting iDrive.

## 3. Classify the readings and verify the result

- [ ] In `native/supralink/dashboard.h` and `native/supralink/plugin.cpp`, resolve the selected temperature rules when the active settings change. Use the same four-wheel classification in both standard and fullscreen views. Apply thresholds to the raw TPMS reading before display rounding. Missing or expired temperature uses the existing unknown state.
- [ ] Extend `native/supralink/test_dashboard.c` with checks immediately below, exactly at and immediately above each of the three Manual thresholds. Cover invalid and stale data, all four corners, °F/°C dashboard display, each existing preset, and Manual-to-preset switching. Check that opening the editor adds zero diagnostic requests.
- [ ] Add preference tests for all three old preset IDs, edits canceled mid-session, a failed save, and a saved Manual profile reopened after restart. Run the host suite with `bash tools/test-host.sh`.
- [ ] Demonstrate selecting Manual, editing a threshold, saving it, and returning to a preset on the ID6 emulator. Check row focus, unit visibility and left/right clipping at 1280 × 480. Record controller behavior and persistence on a parked T24081I head unit as a separate verification step.
