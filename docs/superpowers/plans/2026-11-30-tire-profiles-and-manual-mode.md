# Manual tire temperature settings for iDrive

**Goal** Add Manual to **Options → Tire profile** alongside Michelin Pilot Super Sport, Michelin Pilot Sport 4 S, and Bridgestone Potenza RE-71RZ. One Manual setup applies to all four wheels. The three temperature ranges share two adjustable cutoffs. This milestone covers the temperature editor from [issue #2](https://github.com/kchan438/supralink/issues/2).

## 1. Manual ranges and controller behavior

The [profile picker](previews/tire-profile.png) and [Manual editor](previews/manual-temperatures.png) illustrate the 1280 × 480 menu. The browser prototype uses the T24081I firmware font and the controller graphic from a Toyota J29 emulator menu capture. Native implementation, emulator verification of the controls, and a parked-car check are pending.

The [cutoff adjustment](previews/adjust-temperature.png) shows the value before confirmation. Browser checks covered turning the onscreen knob, pressing to persist one field, Back, linked ranges, and reloading the saved profile.

| Manual menu row | Display example | Pressing the knob opens |
| --- | --- | --- |
| Cold threshold | Below 100°F | The shared cutoff where Cold ends and Warm starts |
| Warm threshold | 100°F up to 145°F, upper limit excluded | A submenu with **Warm starts** and **Hot starts** |
| Hot threshold | 145°F and above | The shared cutoff where Warm ends and Hot starts |

- [ ] Use blue for Cold, green for Warm, and red for Hot. A reading exactly at a cutoff enters the warmer band, on heating or cooling. The sample cutoffs of 100°F and 145°F illustrate personal TPMS display preferences.
- [ ] Rotate the iDrive knob to highlight a row, then press it to edit. Each clockwise detent raises the selected cutoff by 1°F. Each counterclockwise detent lowers it by 1°F. Ignore directional tilt while adjusting. Pressing the knob confirms and saves the field in one action. Back during adjustment cancels only the unconfirmed change.
- [ ] Reflect each confirmed cutoff immediately in both adjoining rows. For example, confirming **Warm starts** at 105°F also makes the Cold row read **Below 105°F**. Show only the three threshold rows on the main Manual screen.

## 2. Implement the editor and local preferences

- [ ] In `native/supralink/resources.py`, append Manual to the three existing catalog choices and generate the Manual menu, Warm submenu and field actions. Regenerate the tracked HMI XML.
- [ ] In `native/supralink/plugin.cpp`, keep one tentative value while adjusting. Prevent the two cutoffs from crossing, keeping at least 1°F between them. On a confirming knob press, atomically persist the active selection and both cutoffs using the existing temporary-file/rename pattern. Update the active dashboard settings after the write succeeds. A failed write keeps the editor open for retry and preserves the last confirmed settings.
- [ ] Read all three legacy single-ID preferences as their original built-in presets. The new versioned preference record retains confirmed Manual cutoffs across preset changes and restarts. Restoring a preset selects its existing catalog bands and colors (blue warming, green normal estimate, orange hot, red cooldown).

## 3. Classify readings and verify behavior

- [ ] In `native/supralink/dashboard.h` and `native/supralink/plugin.cpp`, resolve Manual cutoffs when active settings change and classify the raw TPMS temperature before display rounding. Standard and fullscreen views use the same cutoffs. Invalid or expired samples use the existing unknown presentation.
- [ ] Extend `native/supralink/test_dashboard.c` with readings just below, exactly at, and just above both cutoffs during rising and falling temperatures. Cover all four wheels, display-unit changes, stale samples, and all three existing presets. Opening or using the editor should issue zero extra diagnostic requests.
- [ ] Test editing each shared cutoff from either adjoining row, cancellation after an earlier confirmed edit, rejected writes, legacy model IDs, preset switching and reload after restart. Run `bash tools/test-host.sh`.
- [ ] On the emulator, verify knob rotation, center press, Back, focus and legibility at 1280 × 480. On a parked T24081I, separately check physical rotation versus tilt and confirm persistence after an iDrive restart.
