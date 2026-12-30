# MOST fallback

> SupraLink dashboard Auto prefers MOST. [Tuning controls](TUNING.md#automatic-routing) automatically try ENET first and can use experimental MOST only if no TCP connection opens. bootmod3 burbles require ENET. Ambiguous discovery stops the request. A worker never changes route after sending a request.

On some cars the head unit has no route to the HSFZ diagnostic gateway. Without it the workers cannot connect, so the gauges stay blank and map or code requests fail. Eligible workers can then try to reach the DME through the head unit's own UDS tunnel over MOST.

## Upstream worker examples

| Worker | DSI client name |
| --- | --- |
| BoostDeck (`boostdeck-collector-qnx`) | `boostdeck` |
| ShiftDeck (`shift-deck-qnx`) | `shiftdeck` |
| MHD Maps (`mhd-maps-qnx`) | `mhdmaps` |
| Engine codes (`engine-codes-qnx`) | `enginecodes` |

Upstream bootmod3 uses HSFZ for burble presets. Its other controls can try MOST. xDrive control writes require HSFZ.

## When a worker switches

The [SupraLink dashboard collector](../native/supralink/README.md) uses MOST first in Auto and confirms a DME RPM reading before switching. Its Options menu also supports MOST only and ENET only. Its DME transmission reading uses `4650` on either transport. The DSC wheel and brake-travel reads run only on HSFZ.

The stock workers use these rules:

- A loop worker (BoostDeck, ShiftDeck) switches after 5 failed HSFZ connects in a row. A one-shot worker (MHD Maps, engine codes) switches after 1.
- With no `--host`, a worker goes straight to MOST. The plugins always pass the gateway address, so on a car the switch follows failed connects.
- Once HSFZ has connected in a process, that process never switches to MOST.
- A failed MOST open is closed. A loop worker goes back to HSFZ and tries MOST again after 30 s. For a one-shot worker the failure is final.
- Once on MOST, a worker stays there until it is restarted. If the tunnel drops, a loop worker exits and the plugin starts a new one.

The SupraLink dashboard collector takes `--transport auto|hsfz|most`. Tuning workers reject transport overrides. `auto` is the default, `hsfz` never uses MOST, and `most` ignores `--host`.

## What goes over MOST

- Only the DME (`0x12`). BoostDeck's EGS transmission temperature (`DA12`) stays blank on MOST, and so does its ethanol read (`2C 88 01`).
- Requests use routine `0x0F0B` on FBlock `0x06`, instance `0xF0`, FktID `0x050`, with diagnostic source `0x63`, through `DSYSMOSTServer`.
- A request waits the larger of its own timeout and 2 s. A pending reply extends that up to 5 s in all.
- A reply holds at most 512 bytes, about 127 fault codes. A longer code reply is dropped and shows "No valid code response". A reply that fills all 512 bytes adds "More codes may exist".
- ShiftDeck and the gauges refresh more slowly on MOST. BoostDeck sends each new value as soon as it is read.

## Sharing the tunnel

Workers share the loopback diagnostics lease, as they do on HSFZ. On MOST a loop worker holds it for one request at a time and waits up to 300 ms for it. A one-shot worker holds it for its whole run and waits up to 2 s for it at startup. When a loop worker sees that another worker is waiting, it steps aside before its next request.

SupraLink holds the lease for the life of an ENET socket, including Auto fallback. The collector checks the lease alongside page input. A waiting worker causes the collector to close TCP first, release the lease and allow two 20 ms retry intervals before reconnecting. A busy lease defers reconnects in 20 ms steps. Normal polling has no extra delay. Process exit releases the socket-backed lease, including after a crash. A live owner retains exclusive access until it closes or exits.

The background Auto probe holds a duplicate of the same lease while opening MOST and checking RPM. A waiter interrupts the probe's condition waits. The probe drops its reference before unregistering DSI so slow shutdown cannot keep the gateway busy. Successful recovery returns to per-request ownership on MOST. A busy local lease during initial RPM verification does not start the 30 s transport failure cooldown.

Run `bash tools/test-host.sh` to exercise the collector and the read-only `gateway-reader` fixture against a single-client loopback gateway. This simulation cannot establish the timing of the vehicle gateway or the head unit's DSI implementation.

## Library and limits

- The DSI library is opened with `dlopen` only when a worker falls back, first by name and then from `/opt/sys/lib`. Nothing links against it. If it or one of its functions is missing, MOST stays off for that process. The plugins add `/opt/sys/lib` to the workers' library path.
- A DSI send has no timeout, so `alarm()` bounds each loop on MOST at 60 s and the stop after SIGTERM at 15 s. On SIGTERM a worker unregisters its target and client before it exits.

## Status

- MOST latency may differ from ENET.
- On our own car (2018 320i, N20, NBT EVO), the same tunnel worked fine in our own custom port for DME `22` reads with nothing plugged into OBD.
- OBD `01`, `2F` (maps, exhaust flap, Max Cooling), `19`/`14` and the session change `10` before a refused clear are untested over MOST.
- Two DSI clients at once are untested on a car. This can happen briefly on page switches.
- This port has not run on a car. On the NBT EVO simulator every worker loaded the DSI library, connected to `DSYSMOSTServer` and got "no target", because the simulator has no tunnel. Two workers opened DSI at the same time there and closed cleanly.

## Host tests

Host builds use a fake DSI library selected by `ID6_FAKE_MOST`:

- unset: no library
- `up`: a DME answering every request the workers send
- `drop`: the link is lost at the fifth request
- `no-server`: the library loads but no server answers
- `mhd-refuse`: `up`, but the map request is refused with NRC `31`
- `codes-512`, `codes-513`: `up`, but the code read returns 127 codes in 512 or 513 bytes

`ID6_FAKE_MOST_DELAY_MS` (up to 2000) slows each reply and the close by that many milliseconds. `make -C native test` runs these.

```sh
boostdeck-collector-qnx --host 169.254.x.y --transport hsfz   # never MOST
boostdeck-collector-qnx --transport most --trace              # MOST only
boostdeck-collector-qnx --host 169.254.x.y                    # auto
```
