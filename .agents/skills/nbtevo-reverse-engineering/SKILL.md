---
name: nbtevo-reverse-engineering
description: Map NBTEvo ID6 telemetry providers and service relationships from authorized offline firmware artifacts.
---

# nbtevo-reverse-engineering

Use for requests such as “Which library supports the proposed CDS provider relationship?” Route live probing or access-control testing separately.

1. Identify artifact provenance, hash, architecture and firmware. Use local Ghidra or symbol tools on an authorized copy.
2. Trace imports, exports, strings and cross-references for CPxyVehicle, HMI, CDS and MOST. For SOME/IP, KOMBI or HUD claims, identify both endpoints and the actual call path.
3. Record function address, library, supporting references and unresolved links. Prefer documented internal read interfaces. Label emulator observations separately from installed head-unit behavior.

Start with [the project evidence](../../../native/src/most/dsi_abi.h). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
