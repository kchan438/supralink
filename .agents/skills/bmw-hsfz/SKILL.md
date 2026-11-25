---
name: bmw-hsfz
description: Diagnose ENET gateway socket failures, missing HSFZ acknowledgments and reconnects after ignition cycles.
---

# bmw-hsfz

Use for requests such as “Why did the worker lose ENET after ignition resumed?” Route UDS payload scaling separately.

1. Compare the recorded interface, route and TCP handshake to port 6801 on each platform. Check Windows adapter selection separately from QNX routing.
2. Reassemble the stream before reading the big-endian length and frame type. Check source and destination ECU addresses against the worker. Separate gateway acknowledgment from ECU response.
3. Walk the persistent socket through timeout, close and reconnect using offline timestamps. Verify a fresh response before reporting recovery.

Start with [the project evidence](../../../native/src/diag_link.c). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
