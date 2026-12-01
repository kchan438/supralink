---
name: bmw-cds
description: Investigate CDS property subscriptions, stale vehicle signals and the observed Supra brake pedal plateau around 23%.
---

# bmw-cds

Use for requests such as “Why does the brake pedal display level out near 23%?” Route diagnostic identifier discovery separately.

1. Trace the registered property, callback and consumer. Inventory accelerator, brake, tire pressure, temperature or speed only where the artifacts establish availability.
2. Record raw value, units, timestamps, update frequency and invalid sentinels. Check freshness and source selection before attributing a plateau to a sensor.
3. Compare measured pedal samples with any normalized or pressure-derived estimate and label each series. Treat the reported plateau cause as unresolved.

Start with [the project evidence](../../../native/supralink/test_cds_pedals.cpp). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
