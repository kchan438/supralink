# SupraLink

Use the smallest set of available skills that covers the request. Search the knowledge index, existing docs and relevant implementation before external research. For trivial edits proceed directly. Use project and global skills together when their evidence or workflows complement each other.

| Request or symptom | Start with | Add when relevant |
| --- | --- | --- |
| ENET stops responding after an ignition cycle | bmw-hsfz, systematic-debugging | packet-analysis for a recorded connection |
| Compare successful and failed TCP handshakes | packet-analysis | bmw-hsfz for diagnostic framing |
| Read an ECU value or identify a diagnostic response | bmw-uds | bmw-hsfz for routing, automotive-research for undocumented values |
| Investigate CPxyVehicle, KOMBI or head-unit services | nbtevo-reverse-engineering, automotive-research | Ghidra CLI for authorized binaries |
| Head unit freezes or restarts | qnx-debugging, systematic-debugging | packet-analysis if evidence implicates the connection |
| Trace the MOST diagnostic tunnel | bmw-most | automotive-research for platform applicability |
| Subscribe to a CDS property | bmw-cds | vehicle-telemetry for freshness and units |
| Telemetry is blank, slow or switches sources | vehicle-telemetry | select bmw-hsfz, bmw-most or bmw-cds for the affected source and a profiler for the implemented language |
| Reproduce a failure without the car | ecu-simulator | affected transport skill |
| Deploy a requested verified build to the Pi | raspberry-pi-deployment | hardware-validation for target checks |
| Improve gauges or dashboard density | automotive-ui | vehicle-telemetry for stale or estimated gauges |
| Investigate a regression or check a substantial change | systematic-debugging for failures, code-review for significant diffs | verification-before-completion and relevant regression tests |
| Change a diagnostic parser | bmw-uds, test-driven-development | test partial and coalesced frames against local synthetic fixtures |
| Investigate platform evidence | automotive-research | hardware-validation for a parked-car verification plan |

For a recurring failure, identify the last successful operation and the first failed one. Compare working and failing logs, captures and interface state on a common timeline. Reproduce the supported hypothesis offline, then change the smallest implicated component. Record the regression result, failed experiments, and remaining vehicle check. A retry or timeout adjustment needs evidence from that timeline.

Treat skill selection as guidance. A request to research deployment, simulate a fault or evaluate routing grants no permission to contact hardware. Preserve read-only diagnostics and match each validation claim to its actual target and firmware.
