# Tire profiles and Manual mode implementation plan

**Goal** Give Supra owners a quick way to select their tires, see what each dashboard color means, and set their own temperature and pressure bands in iDrive.

**Spec** [SupraLink issue #2](https://github.com/kchan438/supralink/issues/2). Ship an initial catalog with the editor, then add models in batches. Use the current three saved model IDs throughout.

**Architecture** Generate the picker and its compiled profile table from the same catalog inputs. Resolve the active settings on load or Save. Both display modes classify the four wheels from the existing snapshot. The editor uses a draft and commits it in one local write.

**Stack** Python resource generator, native ID6 HMI XML, C/C++ dashboard and collector, QNX local preferences, and the host replay suite.

## Global constraints

- One temperature profile covers all four wheels. Manual entry uses °F and PSI. Dashboard temperature display can still toggle units. Pressure limits can differ by axle.
- Built-in thresholds describe factory TPMS sensor readings. Label the three existing presets as owner estimates. Pressure ranges describe an explicitly selected cold or warmed-up condition.
- Keep the catalog, file access, and unit conversion for saved settings off the polling path. Preserve the page-specific diagnostic requests and timing.

## Review focus

An owner should be able to upgrade with an existing selection, find a similarly named compound, tell an unconfigured range from a missing reading, back out of a partial edit, and see a valid pressure when only temperature has expired. Each case has a check below.

## 1. Catalog and evidence

**Files** `native/supralink/tire_temperature_profiles.json`, `native/supralink/resources.py`, `assets/generated/tire_profiles.inc`, and a proposed companion inventory `native/supralink/tire_models.json`. The existing numerical catalog mirrors `supra-can/config/tire_temperature_profiles.json`. Both projects currently require three numeric boundaries in that file.

- [ ] Add a generator test with the three legacy profiles and one new model lacking TPMS bands. Assert unique stable IDs, a single default, ordered finite cutoffs when present, and distinct entries for distinct compounds. Reject unrecognized calibration references and action-ID collisions.
- [ ] Keep the existing shared format readable by both projects. Use the companion inventory for additional model IDs, category, exact variant, product source, and threshold evidence. Join on stable ID at build time. Record the measurement method, confidence and basis for each set of cutoffs. A product page alone establishes the model. A tire with no applicable cutoffs can still be selected and customized.
- [ ] Use the Michelin Pilot Sport 4 S as the worked example. Its current **owner-selected** cutoffs are **95, 140, and 158°F** (35, 60, and 70°C). Below 95°F is cold/warming, 95°F begins warm, 140°F begins hot, and 158°F begins cooldown. Classify the raw reading before rounding it for display.
- [ ] Start with the inventory below. Check relevant U.S. Supra wheel/tire sizes and demand from owners or track events before adding each batch. Keep a record of the fitments checked and the evidence gaps. Retain installed or superseded models under their original IDs.

| Picker group | First models to investigate | Coverage source |
| --- | --- | --- |
| Street summer | Keep Michelin Pilot Super Sport and Pilot Sport 4 S. Add Continental ExtremeContact Sport 02 and Bridgestone Potenza Sport. | [Summer comparison](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=329) |
| Street all-season | Michelin Pilot Sport All Season 4 and Continental ExtremeContact DWS 06 Plus | [All-season comparison](https://www.tirerack.com/tires/tests/videoDisplay.jsp?ttid=334) |
| Autocross and time attack | Keep Bridgestone Potenza RE-71RZ. Add RE-71RS, Yokohama ADVAN A052, Falken Azenis RT660+, Nankang Sportnex CR-S and BFGoodrich g-Force Rival S 1.5. | [Track comparison](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=343) |
| Endurance track | Hankook Ventus R-S4, Continental ExtremeContact Force and Falken Azenis RT615K+ | [Endurance test](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=362) |
| Track-focused compounds | Michelin Pilot Sport Cup 2 (240) and Goodyear Eagle F1 Supercar 3R | [Track test](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=345) |

The next expansion candidates include the Firestone Firehawk Indy 500 for street use and the Kumho Ecsta V730 and Yokohama ADVAN Neova AD09 for track use. Owners can nominate a missing tire by exact model and size. This gives each addition a fitment to verify and a threshold question to investigate. [Street test](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=217) · [Track test](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=302)

For each model, look first for guidance explicitly measured at the wheel sensor. Where available, document correlated owner TPMS logs with tire model, size, conditions and session alongside clearly labeled empirical bands. Preserve other measurements as research notes. For example, Nankang specifies a needle at the base of the tread for its CR-S operating window. That window cannot be entered directly as a Supra TPMS preset. [Nankang CR-S technical guidance](https://nankangtyre.co.uk/products/motorsport/cr-s/)

## 2. Picker, Manual editor and persistence

**Files** `native/supralink/resources.py`, `native/supralink/plugin.cpp`, a small host-testable preference codec beside the plugin, and the generated `installer/payload/BoostDeck/BoostDeck.xml`.

- [ ] Put **Manual** and the active selection at the top of **Options → Tire profile**. Group presets by use, then alphabetize by brand/model. Show the exact model, its three cutoffs and their source status in the picker. For an uncalibrated model, show **Limits not set** with a shortcut to Manual.
- [ ] Let the owner open the last saved Manual settings or copy the selected preset's limits into a draft. Offer three rotary fields, **Warm starts**, **Hot starts**, and **Cooldown starts** (1°F steps). A draft copied from an uncalibrated tire starts with empty fields. Use the controller to select, turn to adjust and press to accept the field. **Save** applies the draft. **Cancel/Back** discards it. Choosing a built-in preset restores its original values and keeps the last completed manual setup available.
- [ ] Add **Pressure coloring** with **Off** (default), **Cold**, and **Warmed up**. For each enabled context expose front and rear low/high PSI in 0.1 PSI steps. Let an axle stay unconfigured. Store the two contexts separately so selecting the cold setup cannot accidentally apply warmed-up limits. Make the active context visible when pressure coloring is on.
- [ ] Validate temperature boundaries in strictly increasing order. Each enabled axle needs two finite, positive PSI values with low < high. Permit empty temperature bands as a group for a pressure-only setup. Reject partial entries and stay in the editor with the affected field identified.
- [ ] Continue reading the legacy single-ID file. Write a versioned record containing active selection, last Manual values and pressure context using the existing temporary-file/rename pattern. Activate changes only after a successful save. Test all three old IDs, restart, Cancel/Back, a failed write, truncated data, unknown IDs, and restoring a preset. On missing or unreadable settings use the existing Pilot Sport 4 S default with pressure coloring off.

## 3. Independent wheel readings and colors

**Files** `native/supralink/dashboard.h`, `collector.c`, `factory_tires.h`, and `plugin.cpp` under `native/supralink/`. Extend `test_dashboard.c`, `test_factory_tires.c` and `test_replay.py` there.

- [ ] Start with a replay in which a wheel reports valid PSI and invalid temperature, then reverse the two. The current HSFZ decoder rejects the pair together. Split field validity after validating wheel identity and status. Retain existing transport cadence and duplicate-corner handling. Use each source's available validity and expiry evidence. A fresh diagnostic reply alone cannot establish the age of a cached sensor sample.
- [ ] Classify the tire icon and temperature text from the active temperature boundaries. Use blue for cold/warming, green for warm, orange for hot, and red for cooldown. Classify PSI text independently against the selected axle/context, with both endpoints inside the range. Show a neutral numeric value for fresh data without limits, and a gray dash for a missing or expired value.
- [ ] Test just below, exactly at and just above all three temperature boundaries and both pressure endpoints. Exercise four corners, different front/rear ranges, only one axle configured, pressure off, °F/°C display switching, stale and missing fields, both telemetry paths, and standard/fullscreen parity. Include a stopped wheel-update counter while unrelated dashboard samples continue to arrive. Check that an expired reading cannot keep its previous color.

## 4. Demonstration and acceptance

- [ ] Add the catalog example and ID/units/source rules to `native/supralink/README.md`; add owner instructions for selecting a tire, saving Manual settings, canceling and restoring a preset to `windows/README.md`.
- [ ] Run the generator checks, preference tests and `bash tools/test-host.sh`, including the existing latency regressions for boost, oil pressure and RPM. Check that opening the picker and switching profiles adds zero diagnostic requests.
- [ ] In the emulator, exercise both views with the rotary controller, the longest model name, the last item in each group, a failed save, and return from the editor. Capture the preset → Manual → preset sequence and verify the display updates from the next available sample.
- [ ] Record a separate parked-car check on T24081I for controller navigation, both displays, the selected model and pressure context after an iDrive restart, and fresh/unknown readings where observable. Record unavailable measurements as such. Any future track calibration gets its own evidence entry.
