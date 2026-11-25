---
name: qnx-debugging
description: Triage NBTEvo QNX crashes, freezes, missing services and unexpected reboots from logs and snapshots.
---

# qnx-debugging

Use for requests such as “Did the QNX collector crash or did the head unit reboot?” Route Pi systemd issues separately.

1. Identify firmware, uptime and last known good event. Inventory available inspection tools from supplied QNX evidence before using their syntax.
2. Correlate process identity, service availability, interface/socket state, memory and filesystem space with log discontinuities. Check whether other processes restarted.
3. Report the earliest supported failure and missing evidence. Prefer existing snapshots and read-only observations. Avoid restarts, tracing that stalls services and Linux /proc assumptions.

Start with [the project evidence](../../../tools/clang/target-abi.h). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
