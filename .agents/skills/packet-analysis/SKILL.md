---
name: packet-analysis
description: Compare saved diagnostic PCAP or PCAPNG streams for TCP resets, HSFZ framing and UDS latency.
---

# packet-analysis

Use for requests such as “Where do these working and failing HSFZ captures first diverge?” Route network-wide collection separately.

1. Open authorized saved traffic in Wireshark or tshark offline. Filter tcp.port == 6801 and identify the relevant TCP stream.
2. Compare handshakes, reassembled frames, acknowledgments, retransmissions and resets. Correlate request and reply by direction, addresses, service, DID and time.
3. Report the first divergence with frame numbers and latency. Distinguish missing capture bytes from an ECU timeout. Export only minimal sanitized diagnostic payloads as fixtures.

Start with [the project evidence](../../../native/src/diag_link.c). Use local source search and existing artifacts. Keep vehicle diagnostics read-only and perform fault injection only in offline fixtures.
