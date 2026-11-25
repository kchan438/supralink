---
name: bmw-uds
description: Interpret recorded BMW diagnostic reads, negative responses, DID scaling and polling behavior.
---

# bmw-uds

Use for requests such as “What does this recorded 0x22 response establish?” Route gateway TCP failures separately.

1. Pair each recorded ReadDataByIdentifier request with its ECU, DID and timestamp. Require 0x62 and an echoed DID for a positive response.
2. For 0x7F check the referenced service and negative response code. Keep negative replies, short data, pending replies and elapsed deadlines distinct.
3. Verify payload width, byte order, signedness, scaling and units against a project decoder and known sample. Record poll interval and provenance. Leave unsupported mappings unknown.

Start with [the project evidence](../../../native/src/gauge_core.c). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
