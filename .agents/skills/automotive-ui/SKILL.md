---
name: automotive-ui
description: Design and verify SupraLink gauge layouts, native-style readouts, warnings and stale-data indicators.
---

# automotive-ui

Use for requests such as “Make the tire readouts easier to scan at night.” Route backend-only polling separately.

1. Start from the existing telemetry/UI document and actual target dimensions. Preserve native hierarchy, units and interaction conventions.
2. Exercise the requested layout with wide values, warnings, stale and unavailable samples. Compare day/night contrast, gauge size, typography and touch regions.
3. Use host dashboard tests for logic. Inspect rendered frames for clipping and measure refresh and animation on the relevant target before claiming smooth interaction.

Start with [the project evidence](../../../native/supralink/test_dashboard.c). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
