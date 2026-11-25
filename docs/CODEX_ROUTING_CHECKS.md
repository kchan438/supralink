# SupraLink routing checks

NC-218, 2026-11-25. The bundled Codex CLI ran fresh ephemeral read-only sessions in this checkout. Each session received one ordinary request and an instruction to stop after selecting skills. The table records observed skill-file reads from the execution trace. The README control completed without a tool call.

| Prompt | Expected | Observed |
| --- | --- | --- |
| HSFZ stopped responding after restarting the car | HSFZ and root-cause debugging | Read bmw-hsfz and systematic-debugging. Also consulted diagnosing-bugs, which overlaps. |
| Find undocumented head unit vehicle services | ID6 analysis and platform research | Read nbtevo-reverse-engineering and automotive-research. |
| Compare successful and unsuccessful TCP connections | Capture analysis | Read packet-analysis. |
| Can we test telemetry without the car? | Offline simulation | Read ecu-simulator. |
| Improve dashboard information density | Gauge design | Read automotive-ui. |
| Check why the QNX head unit crashed | QNX and root-cause debugging | Read qnx-debugging and systematic-debugging. |
| Make sure my latest changes did not break anything | Review and verification | Read code-review and verification-before-completion. The session identified a stale differential-review reference, subsequently corrected in the routing table. |
| Deploy the latest build to the Raspberry Pi | Pi deployment | Read raspberry-pi-deployment and identified the need to distinguish the Pi target from the QNX head-unit build. |
| Fix a typo in a README | No domain workflow | No skill read. |

The app-server skills/list method discovered all 13 repository skills without metadata errors. The bundled skill-creator validator accepted all 13. Sessions sometimes reread an entry or consulted an overlapping general skill. These examples establish observed routing on this desktop and checkout. Repeat the same prompts after substantial description or plugin changes, checking the actual skill reads separately from the final answer. Run deployment and vehicle prompts in routing-only mode.
