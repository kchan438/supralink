# Manual tire temperature and pressure settings for iDrive

**Goal** Replace tire-model selection with two direct entries in Options. Tire temperature sets one pair of cutoffs for all four wheels. Tire pressure sets optional front and rear PSI ranges. These ranges are owner preferences for interpreting factory TPMS readings. [Issue #2](https://github.com/kchan438/supralink/issues/2)

The [Options menu](previews/options.png), [temperature editor](previews/manual-temperatures.png), [cutoff adjustment](previews/adjust-temperature.png), and [pressure editor](previews/pressure-ranges.png) illustrate the proposed 1280 × 480 UI. The browser preview uses the T24081I font and a controller graphic from a Toyota J29 emulator capture. The following milestones cover the work needed in the native dashboard.

Browser checks exercised knob rotation, per-field confirmation, Back, reload, independent axle and pressure-context settings, clearing an axle, and moving between the two editors. The pressure screenshot shows example values entered during testing. New installations start with empty pressure ranges.

## 1. Shared settings and upgrade behavior

- [x] Read existing single-ID preferences from the current plugin preference path. For each known model, map its `cold_below` and `hot_at` values to the two manual cutoffs. The former orange and red bands become one Hot range beginning at the old `hot_at`. For a fresh install or unreadable legacy ID, start at **95°F** and **140°F**, the previous default's two corresponding boundaries. Keep these editable.
- [x] Store the two cutoffs, selected pressure context, and independently optional front/rear pressure pairs per context in one versioned record. Start pressure coloring at Off, with both contexts unconfigured. Reuse the plugin's temporary-file/rename persistence and activate each confirmed change only after the write succeeds.
- [x] Cover migration for all three old IDs, fresh install, malformed records, canceled edits, failed writes, and a restart after a successful edit in host-side preference tests.

## 2. Direct iDrive controls

- [x] In `native/supralink/resources.py` replace the generated model list with **Tire temperature** and **Tire pressure** under Options. Generate states, actions and models for both editors and rebuild the tracked HMI XML. Wire the controls in `native/supralink/plugin.cpp` using one tentative field while editing.
- [x] Turning the knob moves the highlight or adjusts the active value. In editing mode each detent changes temperature by 1°F or pressure by 0.1 PSI. Pressing confirms and persists the field. Back cancels only the unconfirmed adjustment. Directional tilt must never change values.
- [x] In Tire temperature, offer **Cold**, **Warm**, and **Hot**. Cold edits the Cold/Warm cutoff, Hot edits the Warm/Hot cutoff, and Warm opens either cutoff. Enforce at least 1°F between the cutoffs. Confirming a cutoff updates both adjoining ranges.
- [x] In Tire pressure, offer **Off**, **Cold**, and **Warmed up**. Remember a separate pair of front and rear ranges for each active context. Either axle may be unset or explicitly cleared. Require finite positive PSI and low < high. For a new range, keep neutral PSI until both endpoints are confirmed. The UI should identify the active pressure context wherever the owner interprets the pressure colors.

## 3. Apply temperature and pressure colors independently

- [x] In `native/supralink/dashboard.h` and `native/supralink/plugin.cpp`, classify raw valid temperature before rounding. Below Warm is blue, Warm up to Hot is green, and Hot or above is red. Both the icon and temperature text use that wheel's temperature. Equality enters the warmer band in either direction.
- [x] Classify pressure against the wheel's axle and the active pressure context. Both PSI endpoints count as in range. A valid reading stays numeric and neutral while coloring is off or that axle is unset. Missing or stale data gives an unknown indication for that measurement alone.
- [x] Exercise mixed-validity HSFZ wheel records in `native/supralink/test_replay.py`. Retain valid sibling measurements, mapping and expiry behavior in the collector and factory fallback path. Exercise both paths in `test_dashboard.c` and `test_factory_tires.c`.

## 4. Verify on the host and head unit

- [x] Test just below, exactly at and just above each cutoff, both axles, switching contexts and clearing ranges. Verify all four corners in standard and fullscreen views. Run `bash tools/test-host.sh`, including existing polling regressions. Using either editor should add zero diagnostic requests.
- [ ] On a parked T24081I, verify physical rotation versus tilt, persistence after restarting iDrive, and display of available wheel readings in both dashboard views.

### Validation evidence

- **Browser prototype.** Both editors exercised field confirmation, Back, reload, independent pressure contexts and axles, and clearing a range. The images above show the design preview.
- **Host.** The full offline suite exercised both wheel data sources, mixed validity, polling timing, migration from all three former profiles, exact temperature boundaries, inclusive PSI limits, cancel, failed writes and reloading saved preferences. An in-memory Screen window verified the color layers for all four wheels and the active-context caption. The POSIX installer suite exercised preference preservation and rollback.
- **F32 X20511I emulator.** On the native controller, two clockwise turns previewed 97°F from a saved 95°F. Back restored 95°F. One subsequent turn displayed 96°F, upward tilt left it at 96°F, and pressing confirmed it. The nested Warm editor opened at that same 96°F cutoff.
- **Pressure in the emulator.** Pressing with zero turns accepted 30.0 PSI. The saved record retained Cold front at 30.0–30.2 PSI and Warmed up front at 29.9–30.1 PSI. In both contexts, both above-range front pressures were red and the unset rear axle stayed white. The F32 standard-view fixture displayed the changing values and pressure context but lacked the static dashboard artwork. These guest captures were scaled from 1440 × 540 to 1280 × 480. [Temperature](previews/f32-tire-temperature.png) · [Warmed up front pressure](previews/f32-front-pressure.png) · [Overview with Warmed up front and unconfigured rear](previews/f32-pressure-colors.png)
- **Restart and Back.** A fresh, uninstrumented F32 process loaded the previous 48-byte settings record. Overview displayed WARMED UP PSI, and the temperature editor reopened at 96°F/140°F. Back from Warm let the next Cold turn save 97°F. Back from Front let the next pressure selection immediately switch to Cold and redisplay its 30.0–30.2 PSI front range. The fullscreen Options menu exposed one checkbox, and pressing it returned to the dashboard.
- **Parked car.** The T24081I physical controller, wheel sensors and installed Toyota dashboard appearance still need an in-car check.
