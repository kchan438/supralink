# G-meter page and Cooling review

**Owner request.** Add a sixth fixed page to SupraLink with a G-meter, signed lateral and longitudinal G, highest sustained G in each direction, live oil pressure, and the lowest pressure observed in the last completed sustained turn. Review the current Cooling readings under [issue #3](https://github.com/kchan438/supralink/issues/3). [Issue #2](https://github.com/kchan438/supralink/issues/2) covered the tire settings and is closed.

**Target.** Toyota GR Supra, NBTevo_T24081I, using the native C/C++ plugin, its existing diagnostic worker, and the standard and fullscreen layouts. The browser preview uses synthetic cornering data to review the layout, display orientation and marker behavior. [Interactive G-meter preview](previews/g-meter.html) · [Dashboard screenshot](previews/g-meter.png)

## What is on Cooling today?

| Display | Meaning | Evidence and proposed disposition |
| --- | --- | --- |
| Engine coolant | Engine coolant temperature, DME `4300` | The Supra CAN registry marks this channel validated. Keep it as the primary number. |
| Radiator outlet | Coolant temperature leaving the radiator, DME `5890` | The matching DME definition names the sensor. An archived read timed out during a connection fault. Verify a positive sample before relying on it. |
| Temperature difference | Engine coolant minus radiator outlet | Available when both readings are valid. Review together with the outlet reading. |
| Pump target | Requested electric water-pump speed, DME `4306`, RPM | The owner's October 9 session recorded a request-out-of-range response. |
| Pump actual | Reported electric water-pump speed, DME `58EA`, RPM | Same session and response. |
| Pump current | Electric water-pump current, DME `58ED`, A | Same session and response. |
| Cooling workload | Supra CAN's modeled percentage using both temperatures, all three pump channels and vehicle speed | Any missing input blanks the score. Vehicle speed is an input but has no visible tile. |

The historical log names the connection as engine ECU `0x12` and records individual rejections of all three pump reads. It cannot identify which fields the owner saw on a later build. For the Cooling redesign, keep engine coolant, review radiator outlet and its delta together, and propose replacing the pump panel and workload score with **oil temperature and transmission temperature**. Both are existing inputs that let the driver compare fluid temperatures through a session. Adding them to this page would change its active poll list. Keep this proposal for the page review before changing the existing layout. [Current layout](../../../native/supralink/artwork/layout.json) · [Decoder and inputs](../../../native/supralink/dashboard.h) · [Workload formula](../../../native/supralink/topic_values.h) · [Recorded pump replies in the sibling project](../../../../supra-can/logs/Supra%20ECU%20test%20logs%20-%202026-10-09/logs/enet-activity-1791597628580353235-8580-0001.jsonl)

## How the Pi dashboard compares

Supra CAN's Pi navigation in the checked `origin/main` revision, in order, is RaceBox GPS Diagnostics, Lap Timer, Boost Gauge (startup), Tires & Chassis, Oil Safety, Cooling, Air Intake, Ignition, Fuel System, Transmission, Driving Dynamics, Car Electrical, and Pi Stats. SupraLink currently has Overview, Oil, Coolant, Air, and Ignition. Append G-meter after Ignition so the first five keep their positions. [Pi app navigation](https://github.com/kchan438/supra-can/blob/351aeee9b23adc938a17ae38c30e409a99e5b2ec/ui/app.py#L88-L104) · [Pi page configuration](https://github.com/kchan438/supra-can/blob/351aeee9b23adc938a17ae38c30e409a99e5b2ec/config/dashboard.json)

Driving Dynamics shows lateral, longitudinal and combined G, plus speed. Its cursor is smoothed and its trail lasts 1.8 seconds. Its peaks are the greatest instantaneous combined magnitude in each of four quadrants. A single valid sample can set a peak. Carry over the familiar two-axis plot. Calculate the requested four sustained directional records separately. [Pi peak logic](https://github.com/kchan438/supra-can/blob/351aeee9b23adc938a17ae38c30e409a99e5b2ec/ui/screens/g_meter_screen.py#L634-L672) · [Peak test](https://github.com/kchan438/supra-can/blob/351aeee9b23adc938a17ae38c30e409a99e5b2ec/tests/test_g_meter_smoothing.py#L94-L111)

## Plot orientation and peak markers

Forward acceleration appears below center on the negative vertical half of the plot. Braking appears above center. Right turns plot to the right. The signed live numbers use vehicle acceleration: forward acceleration reads positive and braking reads negative. Apply the display convention once to the live dot, trail and recorded sample positions. Verify the sign of each input channel against a known maneuver before accepting vehicle behavior.

Use a filled cyan dot for live G. For each visited quadrant, retain the fresh paired sample with the greatest combined magnitude, calculated as the square root of lateral G squared plus longitudinal G squared. Place an outlined amber diamond at those exact coordinates. A peak from an earlier corner stays put while the live dot moves away. A missing axis prevents recording a pair. Drawing separate one-second records as marks on their respective axes preserves the distinction between a paired sample and a directional record.

Match the Oil page's black cards, teal outlines, compact captions and pressure scale. The cyan bar shows current PSI. The amber tick shows the lowest sample from the last completed sustained turn. The tick and numeric minimum refer to the same turn. An absent sample uses a dash.

**Browser check.** At 1280 × 480, the synthetic brake-entry sample reads −0.38 longitudinal g above center and the exit sample reads +0.46 g below center. The earlier braking diamond stays in place during exit. The four one-second tick positions match the numerical records. Signal loss hides the live dot and current values while preserving completed records. A new session starts without a held minimum. The replay, pause, resume and scene controls were exercised in Edge.

## Implementation milestones

### 1. Establish fresh samples on this page

- [ ] Reuse the existing DME oil-pressure reading, `4436`. The matching DME definition calls it actual **absolute** oil pressure in hPa. Use the existing PSI conversion and the same pressure reference for live and last-turn values. Only accept replies acquired while this page was active. Carry the oil read's own monotonic timestamp through `collector.c` and the `dashboard.h` snapshot so a later paint cannot turn cached oil pressure into a new minimum. Update host replay readers if the frame changes.
- [ ] Exercise the factory `driving.acceleration` CDS property on the same native connector used for pedals. The T24081I callback formats `acceleration.lateral` and `acceleration.longitudinal` together. Reject a missing field or the unavailable value `65535.00` for each axis independently. Separate the cached initial fetch from subsequent notifications, convert physical acceleration from m/s² to g once, and verify scale and physical signs against an independent motion reference. Event receipt time bounds association with oil replies. It cannot establish simultaneous sensor acquisition. [CDS property and subscription](https://bimmergestalt.github.io/BMWConnectedAnalysis/cds/) · [Independent app's EntryNav2 observations](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2)
- [ ] If CDS delivers insufficient fresh updates to establish a sustained interval, evaluate the page-only DME reads `4812` (lateral, signed big-endian word ÷ 640 in m/s²) and `4811` (longitudinal, signed byte × 0.217 in m/s²). Divide by 9.80665 to display g. A stationary positive longitudinal reply exists. Moving direction and repeat cadence for the pair remain open. Compare delivery before selecting a source. Break an in-progress window when switching sources. [Matching DME definitions](https://github.com/emdzej/ediabasx-docs-sgbd/blob/b644de8fbfbb4b207f57794e3c7894dc1dc58627/docs/sgbd/dme8ff_r.md#L31965-L31966)

### 2. Calculate four sustained records and last-turn oil pressure

- [ ] Start with a **1.0-second hold**. For each direction, find the largest G level met or exceeded throughout a full second of fresh observations on that axis. For example, a second at 0.80 g with one 1.20 g spike earns 0.80 g. Use raw samples for the records. Any visual smoothing applies only to the moving dot. Retain completed records through page changes for the app session. Accumulate only while this page is receiving data.
- [ ] A turn qualifies after at least **0.30 lateral g** on the same side for **1.0 second**. After qualification, exit below **0.20 g** or on a direction change. Include pressure samples from turn entry through the last confirmed in-turn observation. Keep the preceding completed turn on screen until the next one finishes. An immediate reversal can start a new candidate on the opposite side. Braking on a straight cannot create a turn.
- [ ] Use separate timestamps for G and PSI. Treat an axis observation gap over **250 ms** as a break in continuity. Invalidate a candidate interrupted by page exit, source loss, or reconnect. Show a dash for a completed turn with insufficient pressure coverage, including gaps over 250 ms. Live PSI and any valid G axis remain independently usable. These thresholds are proposed engineering defaults for replay and owner review.
- [ ] Exercise duration boundaries, an isolated spike, left/right transitions, held values, a genuine 0 PSI, low pressure just before entry and just after exit, stale/cached samples, pressure loss, and page changes. Process every fresh sample before display coalescing so a brief pressure dip received by SupraLink survives a skipped paint.

### 3. Add the sixth native page and verify it offline

- [ ] Add the sixth footer hit target, resource, focus and swipe handling in `resources.py`, `fullscreen_art.py`, `fullscreen.h` and `plugin.cpp`. Give it an action distinct from the current temperature-toggle action 53. Update the native atlas and both generated resource sets. Exercise Ignition → G-meter → Ignition with the knob, touch and swipe.
- [ ] Draw the live dot, a held sample in each visited quadrant, directional sustained records and both signed numbers. Check acceleration on the lower half and braking on the upper half. Replay a peak during braking followed by a lower-load corner exit. Confirm the diamond stays at the earlier sample while the dot moves, and check a reversal and missing data. Verify the pressure bar and last-turn tick against the displayed PSI. Record normal and unavailable frames at 1280 × 480.
- [ ] Replay steady turns with known pressure dips, turn reversals, mixed-valid callbacks and delayed oil replies. Compare the existing Overview boost/shift-light and Oil latency benchmarks with the baseline. Verify no new queries on existing pages. Check normal and fullscreen control behavior in the emulator. Report host results, emulator behavior and subsequent car evidence separately.

### 4. Review Cooling under issue #3

- [ ] Compare the current coolant, oil and transmission readings in existing evidence. Review the proposed three-temperature layout, and retain a radiator tile and delta only if a fresh radiator value is demonstrated. Document which rows an owner can interpret, their freshness, and the poll cost of the revised page.
