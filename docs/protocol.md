# Moisture protocol

**Current — discovery.** The node joins as an always-awake Minimal Thread Device. Its parent and node must share compatible network settings. On attachment, discovery depends on successful SRP registration and the OTBR advertising proxy. The service instance is `moist-<16 lowercase hex node ID>`, type `_moisture._udp`, port 4242, with TXT `version=2`. The collector resolves the IPv6 endpoint via DNS-SD. Attachment alone does not establish a session.

## Wire exchange

**Current.** The collector keeps its UDP endpoint across the exchange. These are separate ASCII datagrams. Field order matters. Each datagram ends after the final value, without a newline or terminating NUL.

```text
OPEN version=2 request=42
OPEN_ACK version=2 request=42 session=123 interval_ms=1200000 node=0123456789abcdef dry_1e4_us=13750 wet_1e4_us=14000
DATA version=2 node=0123456789abcdef session=123 seq=1 status=0 us=8.0625,8.0000,8.1250,8.0000,8.0625,8.0000,8.1250,8.0000,8.0625,8.0000
DATA_ACK session=123 seq=1
```

The node echoes the request, assigns a nonzero 32-bit session ID, and starts the sequence at 1 for the first batch. Valid samples are decimal microseconds in 0.0625 µs increments through 10,000 µs, emitted with four fractional digits. There are ten entries in acquisition order. A failed sample is `-1` and an acquisition error produces a negative status. Zero status means all samples succeeded.

OPEN_ACK includes both calibration fields only for a valid cached pair, in units of 0.0001 µs, with 0 ≤ dry < wet ≤ 100,000,000. Otherwise it ends at the node ID. Every successful save schedules CAL node=<node> session=<session> seq=<revision> changed=<dry|wet> dry_1e4_us=<dry> wet_1e4_us=<wet>. The unchanged endpoint may be -1. The node retries the latest snapshot until CAL_ACK session=<session> seq=<revision>, backing off from 5 to 60 seconds. DATA continues to contain raw times.

## Ownership and deadlines

| Event | Current behavior |
|---|---|
| First OPEN or new request from owning peer | Start a new session and schedule the first batch immediately. Subsequent sample deadlines are 20 minutes apart. |
| Same OPEN from owning IPv6 address and port | Reply with OPEN_ACK and refresh contact. Preserve the session, sequence, and sample schedule. A different endpoint receives `ERROR busy` while the session is active. |
| Missing DATA_ACK | Resend the same payload and sequence at five-second intervals, up to three total send attempts including local send errors. After the final wait, drop the pending batch. Later scheduled batches can proceed. |
| ACK for pending batch | Only a matching endpoint, session, and sequence clear the pending payload and refresh contact. |
| Thread detach or 25 minutes without valid contact | The node clears its session and pending transmission. A later OPEN can start a fresh session. Results tagged with a former session are discarded. |
| Collector sees no new DATA | At the compatible collector revision the deadline is the announced interval plus two minutes, or 22 minutes here. The collector retries OPEN. This timer belongs to the Pi. |

## Compatibility

**Current.** An older averaged DATA schema also used version 2. Check field layout and calibration support as well as the version. Collector commit `12ace5f` accepts this node's raw batches and OPEN_ACK with or without the calibration suffix. Collector `cbed0ea` accepts raw batches but rejects the suffix. These revisions identify parser behavior. The firmware and collector deployed to a particular device require separate verification.

**Agreed.** The Pi's durable capture and deduplication requirements are recorded in [requirements](requirements.md).
