# SupraLink evidence index

Start with [the signal register](signals.json) for signal provenance. The review baseline is commit `cdbeac2`, checked on 2026-11-25. The repository had one import commit and its GitHub issue list returned no entries across all states. The October captures cited by the factory report predate the import.

| Question | Start here | Scope |
| --- | --- | --- |
| Which ECU, CDS property or HMI service owns a signal? | [Factory telemetry report](../docs/SUPRALINK_FACTORY_TELEMETRY_AND_UI.md) | Includes the J29 network diagram, ECU revisions, T24081I firmware evidence and historical observations. |
| Why does HSFZ loss affect some gauges more than others? | [MOST transport notes](../docs/MOST.md), [custom collector](../native/supralink/collector.c) | The stock worker and custom collector have different switch policies. The implemented tunnel serves DME reads. DSC coverage on HSFZ does not transfer to MOST. |
| Which bench can exercise the real collector? | [Fallback integration harness](../native/supralink/test_most_fallback.py), [host suite](../tools/test-host.sh) | Uses host binaries, loopback HSFZ and fake DSI. |
| How can I check synthetic ECU responses on Windows? | [Offline replay](../tests/simulators/test_ecu_responses.py) | Run `python -B -m unittest discover -s tests/simulators` at the repository root. No compiler, socket or car required. |

## Investigating a restart or blank display

1. Identify the firmware, collector version, affected signals and last fresh sample. Compare good and failing runs at the same observation point. Separate host observations from head-unit observations.
2. Build a timeline from available logs or authorized, sanitized captures. Record connection attempt, handshake outcome, first diagnostic response, disconnect, fallback source and first fresh value. With no capture or QNX interface evidence, leave the failing layer open.
3. Choose the smallest discriminating test. Replay ECU responses for a decoder question. Use the collector fallback harness for a connected-but-silent gateway or transport loss. A CDS value arriving separately does not establish that the diagnostic connection recovered.
4. Record the hypothesis, expected outcome, observed result and evidence level before changing retries or timeouts. For an application fix, rerun the failing case and the working control. Index a failed experiment with its firmware, source and the new evidence needed to revisit it.
5. For later owner-authorized parked testing, record build and ignition state, compare timestamps before and after restart, and check which signals regain fresh samples. Pass each signal only when its expected source delivers a new valid value. Record unavailable signals separately. This observation requires no coding or deployment.

## Findings that prevent repeated experiments

- The historical wheel decoder accepted 8 of 52 documented position codes in a host check. A muted wheel was also rejected. Both can explain missing values. Distinguishing them on the installed build requires per-wheel status and a correlated response. See the factory report above.
- The project brief reports a brake indication around 23%. Its cause and relationship to physical travel remain open. Keep contact, hydraulic pressure and calibrated travel separate. An estimated bar needs an explicit estimate label.
- A BMW 320i tunnel report supports further testing. A Supra result requires the same request, target and firmware with a fresh response. For further leads see [ID6 prerelease apps](https://github.com/inotbarnacle/ID6_apps_prerelease), [NBT app packages](https://github.com/tom-pryor/nbtapps-packages) and the [B58 diagnostic table](https://thesecretingredient.neocities.org/bmw/dme/b58/).
