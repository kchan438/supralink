# SupraLink for BoostDeck

SupraLink uses the existing BoostDeck app slot. The archive contains the native app, display resources and telemetry worker. The menu entry and dashboard title are **SupraLink**.

The six pages are Overview, Oil, Cooling, Intake, Ignition and G-meter. The footer tabs select a page, and the native compositor animates the change horizontally. The Oil, Cooling, Intake and Ignition pages use the same card geometry as supra-can. The artwork contains static labels and icons. The ARM plugin draws the numeric values, markers, bars and ignition deviations from CDS pedal callbacks and diagnostic snapshots.

G-meter reads both axes from the head unit and shares the Oil page polling for pressure and RPM. The dot shows the current sample, the diamonds mark the highest combined G in each quadrant, and the white ticks show the highest one-second sustained G in each direction. Forward acceleration plots below center. A sustained turn begins at 0.30 lateral g for one second and ends below 0.20 g or on reversal. The last-turn card shows its minimum sampled pressure in PSI, or in bar with metric units. RPM comes from that reply or the preceding 50 ms within the turn. Missing pressure coverage leaves the minimum blank. The live oil pressure and RPM readouts keep their last reply for up to 2.5 seconds, so the slower MOST reply cadence does not make them blink. Records last for the app session.

The oil minimum and cooling workload are calculated references from supra-can. The ignition strips compare fresh cylinder angles against their median. Turn the iDrive knob in the footer or tap a tab to change pages. The blue bar displays the driver's accelerator percentage from `driving.acceleratorPedal` → `acceleratorPedal.position`. The red bar displays the numeric `driving.brakeContact` → `brakeContact` percentage. The red number sits above the bars and the blue number below. A valid zero displays 0%. An unavailable, invalid or out-of-scale value displays a slash and a dash label.

Fullscreen also listens for single-finger horizontal swipes delivered to its QNX Screen window. Swipe left for the next page and right for the previous page. The selected tab requests iDrive focus so the knob can continue from that page. The window passes touches through to the factory controls. The host tests exercise Screen events. Physical touch routing and focus on T24081I still need a parked check: swipe from Overview to Oil, turn the knob one tab to Coolant, swipe back to Oil, then tap Overview and check the temperature tile still changes units.

Open **My Vehicle → SupraLink** and select **Home**. The head unit subscribes locally and requests the current values when the dashboard becomes visible. It requests a 50 ms notification interval. A held pedal retains its last reported value until a change, error, or session end. The brake property's usable resolution on this Supra needs a parked check. [CDS catalog](https://bimmergestalt.github.io/BMWConnectedAnalysis/cds/)

The collector issues one read at a time for the selected page and publishes each reply. A pipe-readiness notification wakes the HMI dispatcher. If several snapshots have queued, the dispatcher records boost peaks from each one and draws the newest reading once. A periodic callback maintains stale values, shift lights and animations, and also drains the pipe if the watcher is unavailable. The live boost arc has 91 positions (~0.48 PSI per step); the 1-degree in-between frames were dropped to keep the image database below the HMI limit. Page changes take effect after the current diagnostic exchange completes.

A single failed or timed-out read clears the channel in the collector's snapshot. The display keeps that channel's last real reading for three poll intervals, and at least 2.5 seconds, before it shows a dash. One lost MOST request can stall the collector for up to 2 seconds while another app shares the diagnostic tunnel. A held value is not reported as a fresh sample, so the G-meter turn records ignore it. A reading that is genuinely unavailable therefore shows its dash after that hold.

Tap the boost dial to set the peak to the current valid reading. **Options → Units** switches every temperature and pressure together: Imperial shows °F and PSI, Metric shows °C and bar. Metric covers the overview, the tire pressures and the Oil, Intake and G-meter pages, including the pressure scales on Oil and G-meter. Each temperature tile still has its own unit setting by touch. Tapping the four-tire panel changes all four temperatures together. The tire-pressure ranges and temperature cutoffs under Options are still entered in PSI and °F. The shift strip starts enabled. **Options → Toggle shift lights** hides or shows it. It starts lighting within 2,000 RPM of the 6,500 RPM target and flashes at 2 Hz at or above that target. Unit and shift-light preferences are saved in the writable BoostDeck plugin directory.

| Page | Active inputs and target intervals |
|---|---|
| Overview | Boost, shift-light RPM and oil pressure together every 20 ms on HSFZ when grouped reads are fast enough. Individual reads target 40 ms each, with boost and RPM first under contention. AFR 250 ms, intake/oil/coolant/transmission temperatures 1 s, outside temperature 2 s, each wheel about 1 s. Local CDS supplies both pedal bars. |
| Oil | RPM 20 ms, oil pressure on the same grouped reply or every 50 ms individually, oil temperature 1 s |
| Coolant | Coolant and radiator temperatures, pump target/actual/current and vehicle speed 1 s |
| Air | Manifold pressure 33 ms, intake temperature 1 s, outside temperature 2 s |
| Ignition | Six cylinder angles and three ignition summary angles, each targeting 100 ms |

Shared inputs are collected once. The factory tire worker and pedal subscriptions are active only on Overview. SupraLink stops the diagnostic worker when hidden.

On HSFZ, the collector publishes the first fast readings individually before trying a multi-DID read on Overview or Oil. It checks the entire returned list of identifiers and lengths before publishing any values from it. A rejected or incomplete group switches that page to individual reads. A valid group also switches back after three consecutive replies each take at least 40 ms and at least 1.5 times the recent individual DME reply time. MOST uses individual reads throughout. On a busy link the target intervals can stretch, especially for Overview oil pressure, AFR and the wheel readings.

With 10 ms simulated HSFZ replies, the following 95th-percentile gaps were measured between changed values at the collector pipe. Each gauge was observed for six seconds after warmup. Grouped and individual exchanges took the same time in this comparison.

| Gauge | Previous page scheduler | Grouped reads | Individual reads |
|---|---:|---:|---:|
| Overview oil pressure | 521 ms | 22 ms | 45 ms |
| Overview boost / shift-light RPM | 55 ms | 22 ms | 45 ms |
| Oil-page RPM | 52 ms | 22 ms | 31 ms |
| Air manifold pressure | 51 ms | 34 ms | 34 ms |

At 20 ms per individual reply, a separate trial detected all 300 simulated crossings of 6,500 RPM. The 95th-percentile delay from crossing to the first matching collector snapshot went from 85 to 81 ms. Overview oil pressure averaged 5.2 Hz, up from 1.9 Hz. The 95th-percentile gap grew from 0.33 to 0.63 seconds for AFR and from about 1.4 to 2.9 seconds for each wheel. Actual DME group support, sensor sample age and head-unit presentation time require a vehicle measurement.

The collector prefers HSFZ. Five consecutive failed connects or broken exchanges trigger a MOST attempt, including after a previously working connection drops. A DME reply clears the failure count, including a negative UDS response. TCP connect alone does not clear it. If MOST cannot open, the worker continues trying HSFZ and allows 30 seconds before another tunnel attempt. A missing DSI library disables MOST for that worker. While the DME tunnel is active, the worker checks the configured HSFZ gateway every 30 seconds and returns to HSFZ after the DSC identity matches. If the tunnel disconnects, the visible plugin relaunches the worker and HSFZ gets the first attempt again.

On MOST the collector sends only DME reads to ECU `0x12`, including transmission temperature (`22 46 50`). For tires, the display starts an independent factory Vehicle reader when the diagnostic worker switches to MOST or its snapshots age past 1.8 seconds. This also covers startup without either diagnostic transport. The reader requests the measured pressure and temperature, TPM status, and vehicle units once per second from the registered Vehicle endpoint. It clears invalid wheel readings independently and expires status, units, and measurements after 3.5 seconds without a reply. A reply can contain cached wheel values. Both sources use the same manual temperature cutoffs and axle pressure ranges. Fresh HSFZ snapshots take priority and stop the factory reader. The local CDS pedal bars operate independently. The polling intervals above are HSFZ targets. Actual MOST coverage and refresh rates on T24081I still require a vehicle run.

Before page-scoped polling, an eight-second host replay on Overview measured the following intervals between completed diagnostic replies. The 95th percentile means 95% of observed intervals were at or below that value. The byte count includes both HSFZ messages and excludes Ethernet and TCP overhead.

| Simulated reply delay | Completed requests/s across all channels | HSFZ bytes/s | Accelerator p95 | Brake travel p95 | Each wheel's p95 |
|---|---:|---:|---:|---:|---:|
| 10 ms | 94 | 2,369 | 83 ms | 146 ms | 1.36–1.48 s |
| 20 ms | 49 | 1,227 | 225 ms | 286 ms | 2.06–2.11 s |

In the host compositor benchmark, drawing and encoding a changed detail frame took 1.1–1.3 ms of CPU time on the development PC. To measure current collector-pipe intervals with a 20 ms simulated reply, run `test_latency.py "$OUT/host-collector" --reply-ms 20`. Add `--single-only` for a DME that rejects grouped reads or `--per-did` for a DME that spends 20 ms per value in a group. The Oil-page RPM target is provisional. A synchronized recording of the physical tachometer and Oil page during the same RPM rise and fall is needed to measure visible KOMBI lag.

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

## Five-page emulator results

With the parked replay on the F32 X20511I guest, the dashboard displayed the four temperatures from the car photo (63, 63, 61 and 59 °F) with solid blue tires and blue numbers. The mixed-temperature replay showed green, amber and red tires. A missing reading produced a solid gray tire. The earlier DSC-calibrated dashboard included a brake setup screen. Capturing the same position twice displayed “More travel needed,” a moving replay displayed “Vehicle moving,” and a rejected DSC read displayed “No brake reading.” After saving 0 and 32 mm, a 16 mm sample filled half the brake bar. Signal loss restored the unavailable mark.

On the F32 X20511I profile the guest displayed the fixture's 11.9 AFR and all four tire pressures (35.0, 35.3, 35.6 and 35.9 PSI). Each overview temperature control changed units by touch. A boost tap followed by one forward detent opened Oil, and a detail-temperature tap followed by one reverse detent returned to Overview. Direct touches selected all five footer tabs. The compositor test checks stationary outgoing pixels and moving incoming pixels in both directions. The appearance of the selector on Toyota's installed theme still needs a car check.

## Earlier single-page emulator results

On the BMW F32 X20511I Bimmulator profile, the native app opened from My Vehicle. The replay reached all 14 mapped requests and the dashboard received the collector's output through its child-process pipe. A CID tap reset the held 14.3 PSI peak to the current −0.2 PSI. Individual intake, outside, oil, coolant and transmission tiles changed units. A tire-panel tap switched all corners while pressure stayed in PSI. The strip lit progressively, flashed red above target and stayed hidden at redline when disabled in Options. Rejected diagnostic reads cleared the live gauges.

Framebuffer checks on the styled dashboard verified the turbo artwork, centered digital values, right-aligned right tires, and temperature-based colors on all eight tire values and three fluid values. The replay also exercised the blue oil and red transmission bands and the gray unavailable state.

The host replay compared all 17 populated outputs against the pinned Supra decoders. The upstream stock collector's paced transport test exceeded its ten-second deadline on both the feature checkout and an independent export of its base commit. Vehicle firmware T24081I has not been tested with this package.

## Build and test

From this directory on Linux, supply the staged firmware root, the ARM-capable Clang and LLD paths for the plugin, QNX SDP 6.5 for the diagnostic worker, and an output directory. The worker uses the same qcc ARM configuration as the stock native build. The default build uses the emulator's isolated socket stack and guest-forwarded port 46801. An explicitly configured vehicle build accepts the IPv4 address identified by Supra ENET discovery through `SUPRALINK_VEHICLE_GATEWAY` and uses port 6801.

For an installer-managed vehicle build, set `SUPRALINK_VEHICLE_GATEWAY=installer` when invoking `build.sh` and supply the T24081I runtime root. The worker reads the installer's per-app `gateway-ip.txt` and connects on port 6801. A missing or invalid address triggers an immediate MOST attempt. Package the result in a separate output directory from the emulator build. The resulting ZIP contains five native files for the BoostDeck slot. The stock Windows installer embeds its own apps at build time.

```sh
python3 resources.py "$OUT/BoostDeck" --font "$BOLD_FONT_PATH" --regular "$REGULAR_FONT_PATH"
bash build.sh "$STAGED_ROOT" "$OUT"
python3 package.py "$OUT/BoostDeck" "$OUT/SupraLink-emulator.zip"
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

Use a private copy of the F32 profile that already runs BoostDeck. Place the five app files in its existing read-only BoostDeck app folder and the matching worker in its existing writable BoostDeck worker location. The simulator's forwarding rule should point guest port 46801 to the host fixture. Start `fixture.py --phase PATH --trace JSONL --port PORT` on loopback. The phase file accepts `0` for a partial shift bar, `1` for redline, and `2` for rejected diagnostic reads. Both populated phases have deliberately shuffled wheel records.
