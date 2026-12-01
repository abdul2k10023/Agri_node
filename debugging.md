# Agri_node debugging log

2026-11-29 to 2026-12-01

Sections 1-4 preserve the debugging record copied from the Linux checkout at
`9536f16`. Commit IDs in those sections belong to that checkout's local history;
they are not all available in this repository's current branch history. Sections 5-6
record subsequent implementation changes and differences. The old DATA version 1
example below is historical, not the current packet format.

## Setup

- A Raspberry Pi Zero 2 W runs OTBR in Docker. A separate nRF52840
  RCP connects to the Pi over UART at 115200 baud. The nRF52840 moisture
  board joins the Thread network as a child.
- OTBR exposes Thread on wpan0 and advertises sensor services on wlan0.
  The Pi collector discovers _moisture._udp.local. and exchanges unicast
  UDP messages with the sensor on port 4242.

## 1. UART and RCP compatibility

The initial UART check failed until the wiring was corrected. Crossed TX
and RX plus a shared ground produced CRC-valid Spinel protocol and
firmware-version replies.

OTBR then rejected the Thread 1.1 RCP with RadioSpinelIncompatible because
it lacked tx-security and tx-timing. Enabling Thread 1.4 and Nordic
encryption provided tx-security. Enabling CONFIG_NET_PKT_TXTIME also
selected the Nordic delayed-TX path, which failed to link because the
pinned driver does not implement nrf_802154_transmit_raw_at. Disabling
NET_PKT_TXTIME restored the build, but OTBR still reported missing
tx-timing. The RCP fix kept NET_PKT_TXTIME disabled and explicitly enabled
OPENTHREAD_CONFIG_MAC_SOFTWARE_TX_TIMING_ENABLE=1 (radio_rcp commit 1534170).

The first startup test after flashing failed earlier in Spinel
initialization because the radio was disconnected. After reconnecting it,
otbr-agent initialized, accepted the radio capabilities, and responded to
ot-ctl version and state. Thread was initially disabled.

## 2. Collector and moisture firmware protocol

The original Pi collector expected multicast DISCOVER from the sensor_node
test firmware. The updated production firmware is on nrf_moisture_node
(commit 28c139e). It registers _moisture._udp through SRP and waits for
unicast OPEN. The Pi collector was updated to browse the DNS-SD service
on wlan0 and open a unicast session. It retained support for the legacy
DISCOVER path.

## 3. Sensor attached but SRP registration failed

The collector stayed at "discovering". OTBR was leader and its SRP server
was running, but "srp server host" and "srp server service" were empty.
The missing avahi-browse utility prevented a separate mDNS check.
The child table contained the sensor's node ID, ce1a628164d4ef58, and
the sensor answered all three Thread IPv6 pings from OTBR. The sensor
reported role=child and SRP=ToAdd. These checks isolated the failure to
registration before OTBR could advertise the service.

Temporary firmware logs (14bc2da) showed that the sensor selected
[fdde:ad00:beef:0:2e7f:a284:285e:978a]:53537, the SRP endpoint advertised
by OTBR, and repeatedly returned "Failed (1)" with host and service
still ToAdd. Temporary PSA tracing (e76053b) showed that
psa_export_public_key returned -141 (PSA_ERROR_INSUFFICIENT_MEMORY).
The default 1 KiB mbed TLS heap was too small for the P-256 public-key
export required to prepare the sensor's SRP update.

## 4. Fix and verification

Set CONFIG_MBEDTLS_HEAP_SIZE=8192 (de74638). With that build flashed,
the sensor reported SRP=Registered. On 2026-11-30 at 20:34 local time,
the Pi collector logged DNS-SD discovery, OPEN, OPEN_ACK, and:

```text
DATA version=1 node=ce1a628164d4ef58 session=2053833482 seq=1 status=0 us=30,30,30,30,30
```

This confirmed delivery of the first batch and five successful raw
charge-time measurements in microseconds. The sensor entered
SESSION_ACTIVE and showed no retry for sequence 1 in the supplied log
excerpt. The excerpt did not cover the next five-minute batch.

Removed the temporary SRP and PSA diagnostics in 0a84622 and kept the
8 KiB heap. The verified run used the diagnostic build. The cleanup
build and subsequent five-minute delivery were pending when this log
was written.

## 5. Current implementation and reconciliation (2026-12-01)

The Linux PC (`abdul@192.168.178.23`, `/home/abdul/workspace/Agri_node`) had a
clean working tree at `9536f16`, with six local commits rather than uncommitted
edits. Relative to the shared baseline `a0ee890`, its net changes were this
debugging record, the 8 KiB crypto heap and removal of a trailing blank line in
CMakeLists.txt. Temporary SRP/PSA diagnostics were already removed, and the
Zephyr and OpenThread dependency checkouts had no tracked or untracked edits.

The important additional evidence was the raw PSA error: public-key export
returned `-141` (`PSA_ERROR_INSUFFICIENT_MEMORY`). That makes the earlier failure
a confirmed crypto-allocation problem, rather than only a suspected message
buffer or network-connectivity problem. There was no additional sensor source
fix to port from the Linux cleanup state.

In the current Windows checkout, the same symptom recurred: `role=child`,
`SRP=ToAdd`, a selected SRP server, a preferred nonlocal IPv6 address, free
OpenThread message buffers and registration callbacks returning `Failed`.
The Pi could ping the sensor. Clearing a retained deleted SRP registration did
not resolve this occurrence. The generated mbedTLS heap was still 1024 bytes;
free OpenThread message buffers did not measure availability in this separate
crypto heap. SRP's registration signatures require cryptography even though the
application UDP protocol has no authentication/encryption.

The current branch explicitly sets `CONFIG_MBEDTLS_HEAP_SIZE=16384` in
`firmware/prj.conf` (`bb00fe3`). This is 16 KiB, rather than the Linux trial's
8 KiB. The user confirmed that the increase restored operation. The temporary
SRP diagnostic callback, snapshots and extra prints (`cc6fd3f`) were then removed
in `6ec71d1`; normal Thread status reporting remains. No builds were run by this
agent. The historical verified DATA log in section 4 does not prove subsequent
five-minute timing or current DATA version 2 delivery.

Current sensor calculation and telemetry (`477c966`):

- Collect ten raw charging times per report, preserving the GPIO sequence.
- Exclude failed readings, sort a copy, and calculate median-of-halves Q1/Q3.
- Accept values within inclusive `Q1 - margin` through `Q3 + margin`, where
  `margin = max(1.5 * (Q3 - Q1), 40 us)`.
- Require at least three valid and three accepted readings, then average the
  accepted raw times with integer truncation.
- Convert only that average to relative moisture percentage using dry=30 us,
  wet=1450 us and `100 * (average_us - dry) / (wet - dry)`, clamped to 0..100.
- Send only the average and corresponding percentage, plus session metadata,
  every five minutes after the first batch following OPEN. The two-second loop
  applies only to the separate `sensor_debug` branch.

```text
DATA version=2 node=ce1a628164d4ef58 session=123 seq=1 status=0 average_us=640 moisture_pct=42
```

The Pi collector repository was updated separately at `fe42943` to parse DATA
version 2 and retain version 1 control/discovery messages. All 14 protocol tests
passed locally and on the Pi. `sensor-collector.service` was installed and enabled
for boot on `192.168.178.30`; it logs to `/home/abdul/sensor_collector.log` with
rotation and also to the journal. Tests and service startup alone do not prove
end-to-end radio delivery.

The RCP compatibility work in section 1 is historical and outside this sensor
branch. Its cited `1534170` commit is not present in the current local Git object
database; that RCP change was not independently revalidated or ported here.

Before aligning the Linux PC's active branch with origin, preserve its original
six commits on `backup/linux-srp-debug-20261201`. Keep the dependency directories
and generated build outputs; rebuild the updated firmware explicitly before
flashing, since old outputs can still contain the five-value protocol.
## 6. Sensor-owned reporting interval

The current `nrf_moisture_node` control handshake now uses version 2. SRP TXT
advertises `version=2`, OPEN includes only a request ID, and OPEN_ACK announces
the sensor's `SAMPLE_INTERVAL_MS`. The default remains five minutes; setting
`120000U` on the sensor selects two minutes. DATA remains version 2 with the
filtered average and percentage. Historical version 1 examples above remain a
record of the earlier tests.

The Pi collector was updated and deployed at `0c12a6c`: version 2-only SRP and
control, per-sensor announced intervals, and a missing-DATA deadline of interval
plus two minutes. All 19 protocol tests passed locally and on the Pi. Duplicate
DATA and ACKs do not extend the report deadline. The boot-enabled system service
was restarted. At deployment the Pi still advertised the sensor as version 1;
the new sensor firmware must be flashed before the collector will discover it.
