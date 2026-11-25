# Synthetic scenario fixtures

Use successive logical events below as host-double inputs. Derive response bytes and freshness thresholds from the selected decoder. Each row starts with a fresh worker instance.

| Initial condition | Inject in order | Observe |
|---|---|---|
| Gateway available | Handshake, acknowledgment, matching positive UDS reply | First valid sample |
| Established stream | Delayed reply within deadline, then silence past deadline | Latency recorded, previous sample expires |
| Established stream | Negative UDS reply, truncated frame, disconnect | No new valid sample, socket teardown |
| Gateway unavailable | Connection refusal, available MOST double, valid sample | Fallback source recorded |
| Diagnostic sources unavailable | Fresh CDS property, then stop callbacks | Eligible property only, followed by stale or unavailable |
| Simulated ignition cycle | Drop connection, restore gateway, deliver fresh primary reply | Reconnect without reusing buffered data, restore preferred source |

Use a controlled clock for deadline cases. For CDS, exercise the consumer separately when the host worker lacks the subscription interface. Record unsupported transitions as coverage gaps.
