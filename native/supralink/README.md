# SupraLink native app

SupraLink has its own app folder, `/var/opt/hmi/data/ID5/Plugins/SupraLink`, its own library `libSupraLink.so`, worker `supralink-collector-qnx` and connector 130, so it installs next to BoostDeck instead of replacing it. `app_identity.h` holds the folder and worker name. The archive contains the native app, display resources and telemetry worker. The menu entry and dashboard title are **SupraLink**.

The six pages are Overview, Oil & Cooling, Intake, Ignition, G-meter and MHD+. Page changes are immediate. The body and blue footer highlight paint the latest selected page together, including when the knob reverses during a rapid turn. Oil & Cooling shows the oil readings on the left and the cooling readings on the right, one reading per row with its value, a bar with its scale ends and its drive peak, as Ignition lists its cylinders; `oil_cooling_art.py` and `ignition_art.py` generate both backplates and their slots. Intake uses the card geometry of supra-can. The artwork contains static labels and icons. `footer_icons.py` draws the Ignition cylinder and the MHD+ chip into the footers. The ARM plugin draws the numeric values, markers, bars and ignition deviations from CDS pedal callbacks and diagnostic snapshots.

G-meter reads both axes from the head unit and shares the oil pressure and RPM polling of Oil & Cooling. The dot shows the current sample, the diamonds mark the highest combined G in each quadrant, and the white ticks show the highest one-second sustained G in each direction. Forward acceleration plots below center. A sustained turn begins at 0.30 lateral g for one second and ends below 0.20 g or on reversal. The last-turn card shows its minimum sampled pressure in PSI, or in bar with metric units. RPM comes from that reply or the preceding 50 ms within the turn. Missing pressure coverage leaves the minimum blank. Only successful diagnostic reads contribute to turn statistics. Records last for the app session.

MHD+ switches MHD maps 1–4 and MHD Max Cooling, and holds the stock exhaust flap open or closed. Each tile sends one request through the collector's one-shot `--mhd` mode: `2F 01 <map-1>` for a map, `2F 03 00|01` for Max Cooling and the DME actuator control `2F 60 FD` for the flap. A tile is amber while its request is pending and green once the DME echoes it. MHD cannot report the active map, so the page shows the last map the DME accepted. Max Cooling ON needs live engine speed of at least 500 RPM. Tapping a held flap position again returns the flap to automatic control.

The oil minimum and cooling workload are calculated references from supra-can. Ignition displays each raw angle as it arrives. The deviation strips use the median of a complete six-cylinder sweep spanning at most 125 ms. That comparison expires after 250 ms. An outlier must exceed the estimated timing drift within the sweep by at least 3° and recur on the same side of the median in two consecutive sweeps. The Ignition page lists each cylinder with its angle, a deviation bar whose caution and critical zones follow Options > Warning limits, the deviation now and its minimum this drive. An Engine timing card shows the median, the spread once all six cylinders compare, the three DME angles and the worst cylinder of the drive. The page shows reported crank angles, not a knock-retard measurement. Turn the iDrive knob in the footer or tap a tab to change pages. The blue bar displays the driver's accelerator percentage from `driving.acceleratorPedal` → `acceleratorPedal.position`. The red bar displays the numeric `driving.brakeContact` → `brakeContact` percentage. The red number sits above the bars and the blue number below. A valid zero displays 0%. An unavailable, invalid or out-of-scale value displays a slash and a dash label.

The standard dashboard accepts native footer presses, rotary selection actions and gained-focus events. Each native tap target covers the full footer height and the space halfway to each adjacent icon. In fullscreen the dashboard also recognizes horizontal touch or pressed-pointer drags delivered to its QNX Screen window. When Screen delivers the gesture, a left drag in the dashboard body selects the next page and a right drag selects the previous one. Footer taps stay with the native buttons. Parked T24081I checks are needed to establish which events the physical CID actually delivers in each mode and how quickly the knob tracks the driver's hand.

Choose **Options → SupraLink on full screen** to set the view used on future launches from **My Vehicle → SupraLink**. Back from either dashboard view exits directly to My Vehicle. The checkbox and next launch use the same saved preference. Clear the checkbox to return to standard view. If you previously installed the PR #26 test ZIP, reselect your units and check fullscreen once after upgrading. That test build saved Metric in the same bit that the public dashboard used for fullscreen.

Open **My Vehicle → SupraLink** and select **Home**. The head unit subscribes locally and requests the current values when the dashboard becomes visible. It requests a 50 ms notification interval. A held pedal retains its last reported value until a change, error, or session end. The brake property's usable resolution on this Supra needs a parked check. [CDS catalog](https://bimmergestalt.github.io/BMWConnectedAnalysis/cds/)

The collector issues one read at a time for the selected page and publishes each reply. A pipe-readiness notification wakes the HMI dispatcher, which records boost peaks from each snapshot. While the dashboard is visible, a 33 ms timer draws the latest readings and advances animations, shift lights and stale-data indicators. The timer also drains the pipe if the watcher is unavailable. Fullscreen draws directly to QNX Screen. The standard view encodes PNGs for RHMI. The live boost arc has 271 positions (~0.16 PSI per step). The collector switches to readings for the selected page after the current diagnostic exchange completes.

A failed or overdue scalar update shows the last successful reading with a STALE tag. Oil pressure, boost and RPM expire 2.5 seconds after their last successful read. Slower signals expire after three nominal intervals when that is longer. The cooling values of Oil & Cooling, read every 2 s on HSFZ and every 8 s over MOST, turn STALE after one and a half of those reads and expire after three. Reconnecting clears the display cache. Shift lights require fresh RPM.

Tap the boost dial to set the peak to the current valid reading. A reading that rounds to 0.0 PSI or 0.00 bar in the selected units clears the peak and its dial marker. A later nonzero reading starts a new peak. Each temperature tile has its own unit setting. Tapping the four-tire panel changes all four temperatures together. Options → Units sets all temperatures and pressures together. Imperial displays °F and PSI. Metric displays °C and bar. Tire threshold editors use °F and PSI in both modes, as indicated beside their values. The shift strip starts enabled. **Options → Toggle shift lights** hides or shows it. It starts lighting within 2,000 RPM of the 6,500 RPM target and flashes at 2 Hz at or above that target. Unit and shift-light preferences are saved in the writable SupraLink plugin directory.

Overview and the detail pages colour readings with one set of limits. Oil, coolant and gearbox temperatures are blue below 80 °C, green up to their hot limit and red above it. Oil pressure is red below 21.8 PSI (1.5 bar) or below the calculated minimum, and amber within the pressure margin above that minimum. Intake air is amber from the caution limit and red above the critical limit. Outside air is blue at or below 3 °C and amber from 35 °C. A cylinder's ignition deviation is amber from the caution limit and red from the critical limit. **Options → Warning limits** edits eight of these limits in two lists, Temperatures and Oil pressure and ignition. Turn a gauge to change its limit and press it to save. Back leaves the saved value unchanged. **Restore defaults** returns to oil 125 °C, coolant 115 °C, gearbox 120 °C, intake caution 50 °C, intake critical 150 °F (65.6 °C), a 5 PSI pressure margin and ignition 3° and 6°. The limits are saved in `warning-limits` in the plugin directory.

**Options → Bar colors** chooses how the oil, coolant and gearbox bars on Overview and the oil and coolant temperature bars on Oil & Cooling show a reading. The radiator bar beside them always dims its zones and shows the span from the radiator outlet to the coolant temperature on the coolant scale. **All zones**, the default, keeps the cold, normal and hot zones in full colour, as in the original dashboard, and a white tick marks the value. **Active zone** dims the zones and lights only the zone that holds the value. **Fill** dims the zones and fills the bar to the value in the colour of its zone; in this mode a warning also colours the plain bars, such as oil pressure. The number beside a bar keeps its warning colour in every mode. The choice is saved in `bar-colors` in the plugin directory.

**Options → Show STALE** and **Options → Colored values**, below Bar colors, are on by default. Without Show STALE a held reading shows its last value without the STALE tag until it expires and reads --. Without Colored values the readings that have warning limits, and their drive peaks, are white on Overview and the detail pages. The bars, the footer markers and the red shift strip still warn, and the tire values keep their colours. Both settings are saved in `value-display` in the plugin directory.

Each detail page also shows its drive peaks: the highest oil, coolant, radiator, gearbox and intake temperatures, the lowest oil pressure margin, on Oil & Cooling also the oil pressure at that margin, engine speed, cooling workload and water pump speed in a Drive peak column, and, on Ignition, each cylinder's most negative deviation and the worst cylinder. Peaks last until the head unit restarts or until **Options → Reset peak values**, which also clears the boost peak and the footer bars. A short bar above a footer tab shows the worst amber or red warning on that page since it was last on screen. An amber bar blinks while the condition lasts and then stays lit. A red bar keeps blinking until its page is opened, and so does the Overview shift strip, which blinks red in place of the shift lights. A short red event, such as one cylinder pulling timing for a moment while the driver watches the road, therefore stays visible until someone looks at the page. Opening the page clears its bar, and the strip once no other page is red. An ignition reading counts as a current warning for three seconds after the last sweep that exceeded the limit.

**Options → Peak markers**, below Colored values and on by default, puts a small pointer at the drive peak on every bar, so a peak that passed while nobody looked at the display stays visible. The pointers mark the oil, coolant and gearbox bars on Overview; every bar on Oil & Cooling, where oil pressure marks the reading of the lowest margin, with the same pointer before each value of its Drive peak column; outside air, intake air (below its bar) and manifold pressure on Intake; and each cylinder on Ignition. Water pump speed, cooling workload and manifold pressure are read only while their page is open, so their peaks cover only that time, and outside air counts while Overview or Intake is open. The pedal bars and the G-meter have no pointer. On Overview the plugin draws the pointer into a copy of the prerendered bar frame and sends it only when the frame or the peak changes, so the dashboard keeps its 60 components. Off hides the pointers; the Drive peak column and the Max tags stay. Reset peak values clears the pointers too. The setting is saved in `peak-markers` in the plugin directory.

| Page | Active inputs and target intervals |
|---|---|
| Overview | Boost, shift-light RPM and oil pressure together every 20 ms on HSFZ when grouped reads are fast enough. Individual reads target 40 ms each, with boost and RPM first under contention. AFR 250 ms, intake/oil/coolant/transmission temperatures 1 s, outside temperature 2 s, each wheel about 1 s. Local CDS supplies both pedal bars. |
| Oil & Cooling | RPM 20 ms, oil pressure on the same grouped reply or every 50 ms individually, oil temperature 1 s. Coolant and radiator temperatures, pump target/actual/current and vehicle speed 2 s on HSFZ and 8 s over MOST, where one read takes about 300 ms, so engine speed and oil pressure keep most of the link. |
| Air | Manifold pressure 33 ms, intake temperature 1 s, outside temperature 2 s |
| Ignition | Six cylinder angles together every 20 ms when HSFZ supports efficient grouped reads. With individual reads, the collector finishes all six in sequence. The three summary angles target 100 ms and share the available bandwidth. |
| MHD+ | Engine speed from the Overview set. Map, Max Cooling and flap requests run one at a time in the collector's one-shot `--mhd` mode. |

Shared inputs are collected once. The factory tire worker and pedal subscriptions are active only on Overview. SupraLink stops the diagnostic worker when hidden.

While the dashboard is visible, the collector also reads the warning values of the pages that are not on screen in spare turns: oil, coolant, radiator, gearbox and intake temperatures, and oil pressure paired with RPM. On HSFZ it adds boost and a grouped cylinder sweep, which keeps its own one-second clock. At full load the sweep runs every 250 ms, because knock control pulls timing under load: the plugin reads the accelerator from CDS on every page and tells the collector when it reaches 80 %, and again one second after it drops below 70 %. A sweep slower than 50 ms stretches that interval so the sweeps stay below a fifth of the link time. A spare turn uses an idle gap long enough for the read or, on a busy link, one turn every two seconds (every four seconds over MOST), so the visible gauges keep their intervals.

On HSFZ, the collector publishes the first fast readings individually before trying a multi-DID read on Overview, Oil, Ignition or G-meter. It checks the entire returned list of identifiers and lengths before publishing any values from it. A rejected or malformed group switches that page to individual reads. A group with no exclusive readings switches back after three consecutive replies each take at least 40 ms and at least 90% of the combined measured time for its individual reads. The ignition page also falls back when three consecutive groups lose an angle available individually. A missing angle or a group exchange longer than 125 ms withholds the six-way comparison. Completed negative replies count toward the measured time. The worker reevaluates timing on a new connection. MOST uses individual reads throughout. On a busy link the target intervals can stretch, especially for Overview oil pressure, AFR and the wheel readings.

With 10 ms simulated HSFZ replies, the following 95th-percentile gaps were measured between changed values at the collector pipe. Each gauge was observed for six seconds after warmup. Grouped and individual exchanges took the same time in this comparison.

| Gauge | Previous page scheduler | Grouped reads | Individual reads |
|---|---:|---:|---:|
| Overview oil pressure | 521 ms | 22 ms | 45 ms |
| Overview boost / shift-light RPM | 55 ms | 22 ms | 45 ms |
| Oil-page RPM | 52 ms | 22 ms | 31 ms |
| Air manifold pressure | 51 ms | 34 ms | 34 ms |

The offline cylinder benchmark measured fresh publications for each cylinder and elapsed time from the first request to the last reply in a six-cylinder sweep. Each pair below compares `326738204cc3` with the revised scheduler at the same simulated ECU delay. Values are 95th percentiles in milliseconds.

| ECU fixture | Per-cylinder interval, before → after | Six-cylinder sweep, before → after |
|---|---:|---:|
| Grouped reads accepted, 10 ms reply | 101–102 → 21 | 68.9 → 10.2 |
| Individual reads only, 10 ms reply | 101 → 82–83 | 68.9 → 61.7 |
| Individual reads only, 20 ms reply | 183 → 183 | 121.5 → 121.9 |

At 20 ms per individual reply, a separate trial detected all 300 simulated crossings of 6,500 RPM. The 95th-percentile delay from crossing to the first matching collector snapshot went from 85 to 81 ms. Overview oil pressure averaged 5.2 Hz, up from 1.9 Hz. The 95th-percentile gap grew from 0.33 to 0.63 seconds for AFR and from about 1.4 to 2.9 seconds for each wheel. Actual DME group support, sensor sample age and head-unit presentation time require a vehicle measurement.

The collector prefers HSFZ. Five consecutive failed connects or broken DME exchanges trigger a MOST attempt, including after a previously working connection drops. A DME reply clears the failure count, including a negative UDS response. TCP connect alone does not clear it. If MOST cannot open, the worker continues trying HSFZ and allows 30 seconds before another tunnel attempt. A missing DSI library disables MOST for that worker. While the DME tunnel is active, a background thread checks the configured HSFZ gateway every 30 seconds. After a valid DME RPM reply, the collector closes the tunnel and returns to HSFZ. If the tunnel disconnects, the visible plugin relaunches the worker and HSFZ gets the first attempt again. Optional DSC exchanges have a 150 ms deadline. A timeout closes that socket and reconnects immediately, with DSC polling delayed by 10 seconds while DME polling resumes.

On MOST the collector sends only DME reads to ECU `0x12`, including transmission temperature (`22 46 50`). On Overview, an independent factory Vehicle reader fills missing HSFZ pressure and temperature readings for each wheel. Missing readings can occur at startup, when an individual diagnostic reading is unavailable, on MOST, or when diagnostic snapshots age past 1.8 seconds. The reader requests measured pressure and temperature, TPM status, and vehicle units once per second from the registered Vehicle endpoint. It clears invalid wheel readings independently and expires status, units, and measurements after 3.5 seconds without a reply. A reply can contain cached wheel values. Both sources use the same manual temperature cutoffs and axle pressure ranges. Usable HSFZ readings take priority for each measurement. The factory reader stops after HSFZ supplies all eight readings continuously for 3.5 seconds. The local CDS pedal bars operate independently. The polling intervals above are HSFZ targets. Actual MOST coverage and refresh rates on T24081I still require a vehicle run.

Before page-scoped polling, an eight-second host replay on Overview measured the following intervals between completed diagnostic replies. The 95th percentile means 95% of observed intervals were at or below that value. The byte count includes both HSFZ messages and excludes Ethernet and TCP overhead.

| Simulated reply delay | Completed requests/s across all channels | HSFZ bytes/s | Accelerator p95 | Brake travel p95 | Each wheel's p95 |
|---|---:|---:|---:|---:|---:|
| 10 ms | 94 | 2,369 | 83 ms | 146 ms | 1.36–1.48 s |
| 20 ms | 49 | 1,227 | 225 ms | 286 ms | 2.06–2.11 s |

In the host compositor benchmark, drawing and encoding a changed detail frame took 1.1–1.3 ms of CPU time on the development PC. To measure current collector-pipe intervals with a 20 ms simulated reply, run `test_latency.py "$OUT/host-collector" --reply-ms 20`. Add `--single-only` for a DME that rejects grouped reads or `--per-did` for a DME that spends 20 ms per value in a group. The Oil & Cooling RPM target is provisional. A synchronized recording of the physical tachometer and Oil & Cooling during the same RPM rise and fall is needed to measure visible KOMBI lag.

The dial uses the turbo artwork from `supra-can/ui/assets/icons/turbo-cluster.svg`. The tire icon and temperature text use the wheel's TPMS sensor temperature. PSI text uses that wheel's own pressure and the selected axle range.

Choose **Options → Tire temperature** to set two shared cutoffs in °F. Cold is blue, Warm is green and Hot is red. At each cutoff the warmer band begins. Upgrading uses the old tire model's warm and hot starts. A fresh installation starts at 95°F and 140°F. These values are personal display preferences.

Under **Options → Tire pressure**, choose Off, Cold, or Warmed up. Each pressure context retains separate low/high limits for the front and rear axles. Blue means below range, green includes both endpoints and red means above range. Live PSI appears in white when coloring is off or that axle has no complete range. A gray dash represents an unavailable measurement. A caption beside the front-left wheel identifies the active pressure context in both dashboard views.

Turn the iDrive controller to navigate or adjust, and press to confirm a field. Each confirmed change is saved on the head unit. Back cancels the current adjustment. Opening these menus requires no additional diagnostic requests.

Oil, coolant and transmission readings are blue below 80 °C and turn red above 125, 115 and 120 °C respectively. The intervening range is green. Unit changes preserve these bands.

## Request sources

Home stacks AFR, oil pressure in PSI, intake air temperature and outside temperature in the center column. Home and Oil both decode the same DME oil-pressure reading.

The signal reference is `kchan438/supra-can` at `351aeee`. The HSFZ tester address is `F4`. The table lists the physical ECU destination and complete diagnostic request. Temperatures are decoded to Celsius and converted at display time.

| Reading | ECU | Request | Positive payload interpretation |
|---|---:|---|---|
| Boost | 12 | 22 4205 | Big-endian word. `(raw × 20 / 256000 − 1.013) × 14.5038` PSI |
| Shift lights | 12 | 22 4807 | Big-endian word divided by 2 RPM |
| Accelerator pedal position | 12 | 22 5545 | Big-endian word × 0.025%. Accept raw 0–4000. The matching DME definition describes the bus pedal value |
| Intake air | 12 | 22 580F | Byte × 0.75 − 48 °C |
| Outside | 12 | 22 5512 | Byte × 0.5 − 40 °C |
| Oil | 12 | 22 4402 | Big-endian word × 0.75 − 48 °C |
| Coolant | 12 | 22 4300 | Big-endian word × 0.1 − 273.14 °C |
| Transmission | 12 | 22 4650 | Byte × 0.75 − 48 °C |
| DSC identity | 29 | 22 F150 | Require the exact positive response `62 F1 50 0F 25 10` before chassis reads |
| Brake pedal travel | 29 | 22 DBF5 | Eight bytes. First signed big-endian word × 0.01 mm gives travel relative to zero. Diagnostic collector value in millimeters |
| Tire pressure and temperature | 29 | 22 DC98 through 22 DC9B | 24 bytes per record. Assign by reported wheel position. An unavailable or duplicate assignment clears the affected corner. The reception counter and status control freshness independently of pressure and temperature |
| AFR | 12 | 22 5889 | Original BoostDeck measured lambda = big-endian word × 16 / 65535, accepted from 0.5 through 2.0. Multiply by 14.7 for gasoline-equivalent AFR |

The collector checks the response ECU, tester address, service, identifier and payload length. It sends read requests only. The emulator fixture supplies synthetic values. Figures from a replay do not establish compatibility with a particular car.

## T24081I parked display check

In the Supra, the owner confirmed that the graphics returned on `326738204cc3` and observed visibly faster polling. No in-car timing was measured. The owner also observed missed footer taps and intermittent Options-as-Back behavior in both display modes.

Offline, the 1280 × 480 host framebuffer kept the active blue icon aligned with the page during forward turns and reversals. Both swipe directions passed with QNX touch and pointer events. On the F32 emulator, the Options button opened the native menu in both modes. One Back press from fullscreen exited to My Vehicle, and relaunch restored fullscreen. Clearing the setting restored standard mode. The actual checkbox mark was indistinct in this profile.

An F32 native CID comparison used the same horizontal body drags from Oil on the original five-page `cdbeac2` dashboard and this branch’s six-page navigation. On both, a left drag stayed on Oil and a right drag returned to My Vehicle. On the revised dashboard, one native footer tap selected Coolant and a forward/reverse detent pair selected Intake then Coolant. The F32 HMI scene used for these input checks was 800 × 480. With the fullscreen surface visible on F32, a left CID drag also stayed on Coolant and a right drag opened My Vehicle. Physical CID body swiping in either Supra display mode remains unresolved. Check middle-of-page swipes separately from single icon taps and hardware Back in each display mode.

On commit `ac99f30`, the parked T24081I displayed Home's numbers but omitted the gauge artwork and footer icons. Turning the knob did not switch pages in the standard view. Selecting fullscreen left the previous dashboard visible with frozen values even though the cursor could move.

For the replacement build, open Home and check the boost dial, labels and six footer icons. Turn the knob one detent to Oil and one back to Home without pressing it. Enable fullscreen and confirm the dashboard fills the panel, the selected tab changes with the knob, and a changing reading still updates. Exit fullscreen and repeat the page switch in the standard view. Record the result for each view against the installer commit.

## Five-page emulator results

With the parked replay on the F32 X20511I guest, the dashboard displayed the four temperatures from the car photo (63, 63, 61 and 59 °F) with solid blue tires and blue numbers. The mixed-temperature replay showed green, amber and red tires. A missing reading produced a solid gray tire. The earlier DSC-calibrated dashboard included a brake setup screen. Capturing the same position twice displayed “More travel needed,” a moving replay displayed “Vehicle moving,” and a rejected DSC read displayed “No brake reading.” After saving 0 and 32 mm, a 16 mm sample filled half the brake bar. Signal loss restored the unavailable mark.

On the F32 X20511I profile the guest displayed the fixture's 11.9 AFR and all four tire pressures (35.0, 35.3, 35.6 and 35.9 PSI). Each overview temperature control changed units by touch. A boost tap followed by one forward detent opened Oil, and a detail-temperature tap followed by one reverse detent returned to Overview. Direct touches selected all five footer tabs. The compositor test checks stationary outgoing pixels and moving incoming pixels in both directions. The appearance of the selector on Toyota's installed theme still needs a car check.

## Earlier single-page emulator results

On the BMW F32 X20511I Bimmulator profile, the native app opened from My Vehicle. The replay reached all 14 mapped requests and the dashboard received the collector's output through its child-process pipe. A CID tap reset the held 14.3 PSI peak to the current −0.2 PSI. Individual intake, outside, oil, coolant and transmission tiles changed units. A tire-panel tap switched all corners while pressure stayed in PSI. The strip lit progressively, flashed red above target and stayed hidden at redline when disabled in Options. Rejected diagnostic reads cleared the live gauges.

Framebuffer checks on the styled dashboard verified the turbo artwork, centered digital values, right-aligned right tires, and temperature-based colors on all eight tire values and three fluid values. The replay also exercised the blue oil and red transmission bands and the gray unavailable state.

The host replay compared all 17 populated outputs against the pinned Supra decoders. The upstream stock collector's paced transport test exceeded its ten-second deadline on both the feature checkout and an independent export of its base commit. Vehicle firmware T24081I has not been tested with this package.

## Build and test

From this directory on Linux, supply the staged firmware root, the ARM-capable Clang and LLD paths for the plugin, QNX SDP 6.5 for the diagnostic worker, and an output directory. The worker uses the same qcc ARM configuration as the stock native build. The default build uses the emulator's isolated socket stack and guest-forwarded port 46801. An explicitly configured vehicle build accepts the IPv4 address identified by Supra ENET discovery through `SUPRALINK_VEHICLE_GATEWAY` and uses port 6801.

For an installer-managed vehicle build, set `SUPRALINK_VEHICLE_GATEWAY=installer` when invoking `build.sh` and supply the T24081I runtime root. The worker reads the gateway from `gateway-ip.txt` in its own folder, which the Windows installer writes, then from `/var/opt/hmi/data/ID5/gateway-ip.txt`, which iDriveDeck's installer shares between its apps, and otherwise uses the installer's default `169.254.21.3`. It connects on port 6801 and switches to MOST after five failed connects. Package the result in a separate output directory from the emulator build. The resulting ZIP contains the five native files of the SupraLink folder. The stock Windows installer embeds its own apps at build time.

```sh
python3 resources.py "$OUT/SupraLink" --font "$BOLD_FONT_PATH" --regular "$REGULAR_FONT_PATH"
bash build.sh "$STAGED_ROOT" "$OUT"
python3 package.py "$OUT/SupraLink" "$OUT/SupraLink-emulator.zip"
cc -std=c99 -Wall -Wextra -Werror -I"$OUT" test_dashboard.c -o "$OUT/test-dashboard"
"$OUT/test-dashboard"
c++ -std=c++17 -Wall -Wextra -Werror test_cds_pedals.cpp -o "$OUT/test-cds-pedals"
"$OUT/test-cds-pedals"
c++ -std=c++98 -Wall -Wextra -Werror -I"$OUT" test_readout.cpp -lz -o "$OUT/test-readout"
"$OUT/test-readout"
make -C .. test-supralink
python3 -B test_latency.py ../../build/tests/host-worker
```

Pass `--supra-tree PATH` to the replay test to compare engine outputs with the referenced Supra checkout. Separate assertions check pedal endpoints, AFR and wheel assignments. Set the emulator phase file to `drive` for repeating pedal and RPM sweeps.

Set the phase to `colors` for four active tires across three temperature bands, or `limits` for cold oil, normal coolant and hot transmission fluid. The `parked`, `parked-half` and `parked-press` phases provide 0, 16 and 32 mm of brake travel at zero speed. The `parked-no-brake` phase rejects the brake read. All four parked phases retain the reported 59–63 °F wheel temperatures with stationary transmission counters.

Use a private copy of the F32 profile. Place the five app files in a `SupraLink` app folder and the matching worker in the writable `SupraLink` plugin folder. The simulator's forwarding rule should point guest port 46801 to the host fixture. Start `fixture.py --phase PATH --trace JSONL --port PORT` on loopback. The phase file accepts `0` for a partial shift bar, `1` for redline, and `2` for rejected diagnostic reads. Both populated phases have deliberately shuffled wheel records.

## Navigation acceptance on a running iDrive emulator

Use the English BMW F32 1280 × 480 Bimmulator profile with SupraLink installed. Open the dashboard and let its current page settle. Run the following from the checkout on the host that owns the emulator. Supply the HTTP controller and UDP CID ports assigned to that private guest and the path to its Bimmulator runtime. The test uses Python 3.9+ and Pillow.

```sh
python3 tools/test-idrive-navigation.py \
  --control-port "$HMI_HTTP_PORT" --cid-port "$CID_UDP_PORT" \
  --cid-tool "$BIMMULATOR_RUNTIME/tools/idrive-cid-input.py"
```

The test taps all six visible tabs with small offsets in standard and fullscreen modes. It also taps the Overview intake and Oil temperature controls before turning the knob to the adjacent page, repeating the taps to restore their settings. It turns the knob in each direction, sends two detents followed by a reversal at 100 ms intervals, opens and closes Options, and reopens the selected page through My Vehicle. It changes fullscreen with the factory Options checkbox and restores the starting mode and page on success. A page passes once its body caption and footer highlight both identify the expected page for 450 ms. The two readings come from different parts of the guest framebuffer.

The test prints its evidence directory under `build/tests`. Each successful step saves a PNG. `transitions.jsonl` records the observations and elapsed time for each transition. For page checks, the pair is the body page followed by the selected footer tab, indexed 0 through 5. A null value represents an unrecognized frame. On failure the test exits nonzero and saves its last captured screen as `failed.png`. Use `--timeout` to set the per-step deadline and `--evidence` to select a new output directory. Run this separately from `tools/test-host.sh`.
