---
name: ecu-simulator
description: Exercise the host worker offline through synthetic ECU replies, timeouts, disconnects and source recovery.
---

# ecu-simulator

Use for requests such as “Reproduce the gateway dropout without the car.” Route physical ECU qualification separately.

1. Inspect tools/test-host.sh, native/tests/fake_dme.c and native/supralink/test_replay.py. Use Bash, host C/C++ compilers and Python 3 in an isolated host environment.
2. Build the existing host worker. Use only loopback or in-process doubles. Prefer sanitized recorded replies with source provenance. Label invented frames and timing synthetic.
3. Use references/scenarios.md for fault sequences. Assert timestamps, source transitions, bounded retries and valid recovery samples. Record which scenarios the harness actually exercised.

Start with [the project evidence](../../../native/supralink/test_most_fallback.py). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
