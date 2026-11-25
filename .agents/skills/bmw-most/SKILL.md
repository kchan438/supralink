---
name: bmw-most
description: Trace MOST diagnostic routing, DSI server availability and recovery between HSFZ and MOST.
---

# bmw-most

Use for requests such as “Does the worker return to ENET after MOST fallback?” Route CDS property decoding separately.

1. Map the head-unit client, server discovery, diagnostic service and request/response path using native/src/most and the documented platform.
2. Compare observed latency, throughput and availability across primary loss, fallback and primary recovery. Separate server availability from valid diagnostic data.
3. Check transition ordering against native/supralink/test_most_fallback.py. Attribute observations to their exact firmware and distinguish other BMW evidence from Supra measurements.

Start with [the project evidence](../../../docs/MOST.md). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
