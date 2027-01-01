# Behavior and requirements

| Status | Contract |
|---|---|
| Current · acquisition | Collect ten raw times per batch. Represent a failed sample in its original position. A successful sample retains 1/16 µs resolution on the wire. |
| Current · calibration | Button calibration stores the rounded mean of valid samples for each reference. A complete ordered pair can be advertised on the next OPEN. Calibration references persist across reboot. |
| Current · delivery | The node keeps one pending payload in RAM and sends it up to three times. Detachment, session expiry, retry exhaustion, or reboot can discard a batch. There is no node-side replay archive. |
| Agreed · receiver | The Pi must durably save valid DATA before acknowledging it, retain pending data until PC confirmation, and preserve a previously unseen late batch once. A sensor ACK ends the node's retry cycle. It cannot certify PC database receipt. |
| Open · receiver | PC history retention, low-space handling, and whether a late unseen batch should refresh the collector's recovery deadline remain open. |

**Current receiver gap.** At collector revision `12ace5f`, the receive loop ACKs before its log reader queues the batch in SQLite. An unseen sequence below the session high-water mark is acknowledged and omitted from the log. Track implementation and acceptance criteria in the collector's GitHub Issues.

For packet fields, timing, and version compatibility see the [protocol](protocol.md).
