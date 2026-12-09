# How often each dashboard reading updates

The collector schedules work for the selected page. A target interval determines when a request is eligible to run. MOST sends one DME request at a time, so the number of other signals on the page and the duration of each exchange determine how often a value actually arrives.

## Foreground readings on MOST

These are host replay results with every DME request completing successfully in 300 ms. The scheduler ran for one simulated hour on each page with a new connection per run. Median and worst gaps exclude the first minute. They measure time between replies seen by the collector. Vehicle sensor update rates, tunnel contention, transport changes and screen rendering can produce different results on a car. Advance and retard angles, fluid temperatures and other measurements are described in the [signal reference](../native/supralink/README.md).

| Page | Signal | DME DID | Requested interval (Hz) | Median / worst reply gap | Mean Hz |
|---|---|---|---|---|---:|
| Overview | Boost | 4205 | 40 ms (25) | 1.8 / 1.8 s | 0.56 |
| Overview | Engine speed / shift lights | 4807 | 40 ms (25) | 0.9 / 0.9 s | 1.11 |
| Overview | Oil pressure | 4436 | 40 ms (25) | 1.8 / 1.8 s | 0.56 |
| Overview | Measured AFR | 5889 | 250 ms (4) | 1.8 / 1.8 s | 0.56 |
| Overview | Intake, oil, coolant, transmission temperatures | 580F, 4402, 4300, 4650 | 1 s each (1) | 9 / 9 s each | 0.11 |
| Overview | Outside temperature | 5512 | 2 s (0.5) | 9 / 9 s | 0.11 |
| Oil & Cooling | Engine speed | 4807 | 20 ms (50) | 0.9 / 0.9 s | 1.14 |
| Oil & Cooling | Oil pressure | 4436 | 50 ms (20) | 0.9 / 1.8 s | 0.93 |
| Oil & Cooling | Oil temperature | 4402 | 1 s (1) | 2.1 / 2.7 s | 0.48 |
| Oil & Cooling | Coolant and radiator outlet temperatures | 4300, 5890 | 8 s each (0.125) | 9.0 / 9.6 s each | 0.11 |
| Oil & Cooling | Fan request and turbo pump target | 5593, 5910 | 8 s each (0.125) | 9.0 / 9.6 s each | 0.11 |
| Oil & Cooling | Turbo pump actual speed and current | 40E6 | 8 s (0.125), one shared read | 9.0 / 9.6 s | 0.11 |
| Intake | Manifold pressure | 4A2D | 33 ms (30.3) | 0.3 / 1.2 s | 2.04 |
| Intake | Intake air temperature | 580F | 1 s (1) | 1.5 / 2.4 s | 0.62 |
| Intake | Outside temperature | 5512 | 2 s (0.5) | 2.7 / 3.0 s | 0.38 |
| Ignition | Individual cylinder angles 1–6 | 4A49, 4A4A, 4A4C, 4A4D, 4A4E, 4A4F | 20 ms each (50) | 3.0 / 3.3 s each | 0.35 |
| Ignition | Output, actual, target ignition angles | 5624, 59FA, 59FD | 100 ms each (10) | 3.0 / 3.3 s each | 0.35 |
| G-meter | Engine speed and oil pressure | 4807, 4436 | 20 ms (50), 50 ms (20) | 0.6 / 0.9 s each | 1.55 |

On all pages the collector gives visible RPM, oil pressure, boost and AFR priority when they have waited long enough. These budgets use a moving estimate of the duration of a MOST read. At 300 ms a saturated Overview reserves two of six exchanges for shift-light RPM and one apiece for oil pressure, boost and AFR. Temperatures share the remaining capacity. On Overview a due shift-light RPM reading also takes the next turn after two intervening exchanges, including on faster MOST links. At 100 and 150 ms per exchange its maximum reply gaps are 300 and 450 ms respectively. Shared signals retain their scheduling history across page changes. Before this change, at commit `4bbddbe`, the same replay delivered pressure and AFR every 5.4–6.3 s, boost and RPM every 0.9 s, and temperatures every 5.4–8.1 s. The new allocation improves pressure and AFR at the cost of slower boost and temperature updates. Requests for hidden drive-watch temperatures and for oil pressure with companion RPM also consume spare turns on other pages.

Run from the repository root on Linux with Python 3 and a C compiler. The CSV output includes first reply time and individual DID statistics. The test checks the worst shift-light RPM gap. At 200 and 300 ms it also drives the display every 33 ms between replies and switches among Overview, Oil & Cooling and G-meter during in-flight reads.

```sh
python3 native/supralink/test_most_cadence.py --reply-ms 300
python3 native/supralink/test_most_cadence.py --reply-ms 200
```

ENET can group fast reads and polls the cooling signals every 2 seconds on Oil & Cooling. See the [transport and latency comparison](../native/supralink/README.md) and the [implemented page intervals](../native/supralink/dashboard.h).

## Other sources and display freshness

- Overview accelerator and brake use local CDS change subscriptions with a requested 50 ms interval. On MOST the local Vehicle reader requests tire pressure and temperature for all four corners once a second. Cached factory readings expire after 3.5 s. On ENET, eligible DSC wheel readings take precedence.
- G-meter lateral and longitudinal acceleration use a 50 ms CDS subscription. The G trace, directional peaks and turn oil-pressure summary are computed locally. A valid turn summary requires sufficient pressure coverage and an eligible RPM reading.
- Shift lights use fresh RPM. Boost peaks, pressure floor and margin, coolant-to-radiator and intake-to-outside temperature deltas, and drive peaks reuse their inputs. They require no extra diagnostic exchange.
- Individual ignition angles can update independently. The deviation bars compare six readings from a sweep completed within 125 ms. A comparison expires after 250 ms. The median row shows **AWAITING SWEEP** while raw angles are available and no usable comparison exists. Staggered angles during a rev can differ simply because they were sampled at different points in the rev.
- A failed scalar read marks the previous successful reading STALE. An overdue successful reading is also marked STALE. Before a channel has a measured cadence, Overview uses adjacent MOST replies to estimate how long its first polling round will take. Oil temperature on Oil & Cooling also allows time for the first round of cooling probes. The minimum overdue threshold is 250 ms. When successful reads repeatedly arrive more slowly, the deadline uses 1.5 observed periods plus 250 ms. RPM retains a 1 s stale cap. Boost and pressure allow up to six observed MOST exchanges plus 250 ms, with a cap between 1 and 2.25 s. RPM, boost and pressure all expire to dashes at 2.5 s. The other scalars expire after three periods with a 2.5 s floor, using the longest of their base, requested and observed periods. A turbo pump feedback byte of FF explicitly clears current.
- Scalar age starts when a valid reply is received. A shared, unexpired value can carry across page changes on the same live link, retaining its timestamp, existing stale indication and expiry until another valid read. A shared request finishing during a page change can update the displayed value or mark it stale. A new source or link clears those readings. Measurements may initially go stale or expire while their real cadence is being learned. Increasing the hold time cannot recover missing samples.
