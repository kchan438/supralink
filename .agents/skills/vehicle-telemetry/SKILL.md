---
name: vehicle-telemetry
description: Investigate telemetry freshness, source priority, latency, polling cadence and stale dashboard values.
---

# vehicle-telemetry

Use for requests such as “Why does the last reading stay visible after the source drops?” Route pure visual layout changes separately.

1. Trace signal definition, scaling, units, source and sample timestamp from collector to display. Compare intervals on a common clock.
2. Replay valid, invalid, delayed and missing samples. Log source changes, sample age and poll cadence through fallback and preferred-source recovery.
3. Verify expiration against the implementation threshold. Identify live, stale and unavailable readings, and preserve estimated or simulated provenance independently of freshness.

Start with [the project evidence](../../../docs/SUPRALINK_FACTORY_TELEMETRY_AND_UI.md). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
