---
name: hardware-validation
description: Evaluate claims of on-car success and prepare bounded parked-car acceptance checks after offline tests.
---

# hardware-validation

Use for requests such as “What still needs testing on the head unit after host replay passes?” Route general unit-test design separately.

1. Identify the claim, target hardware, firmware and user-visible acceptance condition. Map evidence separately to code inspection, static analysis, unit, integration, simulation, emulator, Pi, head unit and actual vehicle.
2. For each missing gate describe what to test, why, expected behavior, minimum logs, pass/fail threshold and rollback when applicable.
3. Use parked read-only observations for the vehicle gate. Stop on unexpected behavior. Record actual target and result, leaving unavailable gates pending.

Start with [the project evidence](../../../tools/test-host.sh). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
