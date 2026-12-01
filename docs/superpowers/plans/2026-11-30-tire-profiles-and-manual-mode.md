# Manual tire temperature and pressure settings for iDrive

**Goal** Replace tire-model selection with two direct entries in Options. Tire temperature sets one pair of cutoffs for all four wheels. Tire pressure sets optional front and rear PSI ranges. These ranges are owner preferences for interpreting factory TPMS readings. [Issue #2](https://github.com/kchan438/supralink/issues/2)

The [Options menu](previews/options.png), [temperature editor](previews/manual-temperatures.png), [cutoff adjustment](previews/adjust-temperature.png), and [pressure editor](previews/pressure-ranges.png) illustrate the proposed 1280 × 480 UI. The browser preview uses the T24081I font and a controller graphic from a Toyota J29 emulator capture. The following milestones cover the work needed in the native dashboard.

Browser checks exercised knob rotation, per-field confirmation, Back, reload, independent axle and pressure-context settings, clearing an axle, and moving between the two editors. The pressure screenshot shows example values entered during testing. New installations start with empty pressure ranges.

## 1. Shared settings and upgrade behavior

- [ ] Read existing single-ID preferences from the current plugin preference path. For each known model, map its `cold_below` and `hot_at` values to the two manual cutoffs. The former orange and red bands become one Hot range beginning at the old `hot_at`. For a fresh install or unreadable legacy ID, start at **95°F** and **140°F**, the previous default's two corresponding boundaries. Keep these editable.
- [ ] Store the two cutoffs, selected pressure context, and independently optional front/rear pressure pairs per context in one versioned record. Start pressure coloring at Off, with both contexts unconfigured. Reuse the plugin's temporary-file/rename persistence and activate each confirmed change only after the write succeeds.
- [ ] Cover migration for all three old IDs, fresh install, malformed records, canceled edits, failed writes, and a restart after a successful edit in host-side preference tests.

## 2. Direct iDrive controls

- [ ] In `native/supralink/resources.py` replace the generated model list with **Tire temperature** and **Tire pressure** under Options. Generate states, actions and models for both editors and rebuild the tracked HMI XML. Wire the controls in `native/supralink/plugin.cpp` using one tentative field while editing.
- [ ] Turning the knob moves the highlight or adjusts the active value. In editing mode each detent changes temperature by 1°F or pressure by 0.1 PSI. Pressing confirms and persists the field. Back cancels only the unconfirmed adjustment. Directional tilt must never change values.
- [ ] In Tire temperature, offer **Cold**, **Warm**, and **Hot**. Cold edits the Cold/Warm cutoff, Hot edits the Warm/Hot cutoff, and Warm opens either cutoff. Enforce at least 1°F between the cutoffs. Confirming a cutoff updates both adjoining ranges.
- [ ] In Tire pressure, offer **Off**, **Cold**, and **Warmed up**. Remember a separate pair of front and rear ranges for each active context. Either axle may be unset or explicitly cleared. Require finite positive PSI and low < high. For a new range, keep neutral PSI until both endpoints are confirmed. The UI should identify the active pressure context wherever the owner interprets the pressure colors.

## 3. Apply temperature and pressure colors independently

- [ ] In `native/supralink/dashboard.h` and `native/supralink/plugin.cpp`, classify raw valid temperature before rounding. Below Warm is blue, Warm up to Hot is green, and Hot or above is red. Both the icon and temperature text use that wheel's temperature. Equality enters the warmer band in either direction.
- [ ] Classify pressure against the wheel's axle and the active pressure context. Both PSI endpoints count as in range. A valid reading stays numeric and neutral while coloring is off or that axle is unset. Missing or stale data gives an unknown indication for that measurement alone.
- [ ] Exercise mixed-validity HSFZ wheel records in `native/supralink/test_replay.py`. The current wheel decoder accepts pressure and temperature as a pair. Retain valid sibling measurements, mapping and expiry behavior in the collector and factory fallback path. Exercise both paths in `test_dashboard.c` and `test_factory_tires.c`.

## 4. Verify on the host and head unit

- [ ] Test just below, exactly at and just above each cutoff, both axles, switching contexts and clearing ranges. Verify all four corners in standard and fullscreen views. Run `bash tools/test-host.sh`, including existing polling regressions. Using either editor should add zero diagnostic requests.
- [ ] On the emulator, exercise rotary navigation, per-field saving, Back, and restart. Capture the active pressure context, different axle ranges, and an unconfigured axle at 1280 × 480. On a parked T24081I, verify physical rotation versus tilt, persistence after restart, and display of available readings. Record those results separately.
