# Agri_node debugging log

2026-11-29 to 2026-12-04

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

## 7. Repeating high/low charge-time pattern (2026-12-02, unresolved)

The user flashed `sensor_debug` and supplied batches 5..45, approximately
8.6..88.6 seconds uptime. It collects ten consecutive measurements every two
seconds, using 1.5 x IQR filtering with a 40 us minimum margin. All supplied
batches report acquisition and filter status 0. Sensor position, moisture
stability, power source and wiring conditions were not specified at analysis
time; actual moisture must be held constant to interpret this as measurement
error. This debug image has networking and Bluetooth disabled.

Observed raw readings span 640..1556 us. Filtered averages span 789..1116 us,
corresponding to 53..76% with provisional dry=30 us and wet=1450 us. The spread
is present before percentage conversion. There are broad high groups near
24.6, 58.6 and 86.6 seconds, with low groups between them; this is a repeating
pattern, not a demonstrated exact period or a confirmed sinusoid.

Representative supplied batches (raw times in original acquisition order):

| Batch | Uptime ms | Raw us | Accepted | Average us |
| --- | --- | --- | --- | --- |
| 7 | 12592 | 946,885,793,823,823,823,823,762,732,823 | 7 | 810 |
| 9 | 16593 | 1495,1129,946,946,854,793,823,823,823,854 | 9 | 887 |
| 13 | 24594 | 976,1159,1190,1220,1190,1525,1159,946,946,854 | 10 | 1116 |
| 20 | 38591 | 946,854,793,823,823,823,823,732,701,793 | 7 | 818 |
| 30 | 58595 | 976,1098,1190,1190,1190,1098,1434,1007,946,885 | 10 | 1101 |
| 38 | 74591 | 946,854,823,823,793,793,823,762,671,762 | 9 | 789 |
| 44 | 86594 | 1098,1190,1190,1190,1525,1220,946,946,854,793 | 10 | 1095 |

### Confirmed timer-resolution limitation

The inspected debug build's `build/zephyr/.config` (2026-12-02) contains:

```ini
CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC=32768
CONFIG_SYS_CLOCK_TICKS_PER_SEC=32768
CONFIG_NRF_RTC_TIMER=y
CONFIG_CLOCK_CONTROL_NRF_K32SRC_XTAL=y
```

`measure_sensor_us()` uses `k_cycle_get_32()` and `k_cyc_to_us_floor64()`.
In the pinned Zephyr driver, `deps/zephyr/drivers/timer/nrf_rtc_timer.c`,
`sys_clock_cycle_get_32()` returns `z_nrf_rtc_timer_read()`. This is the RTC
counter, not a 64 MHz CPU cycle counter. Its step is
`1000000 / 32768 = 30.517578125 us`; conversion to integer microseconds does not
increase the underlying resolution. Examples match this exactly:

| Counter ticks | Floored microseconds |
| --- | --- |
| 27 | 823 |
| 32 | 976 |
| 39 | 1190 |
| 50 | 1525 |

This explains the 30/31 us quantization. It does not by itself explain a
several-hundred-microsecond repeating excursion. No evidence currently ties
this issue to the SRP crypto heap fixed earlier.

### Hypotheses, not yet established causes

- Periodic electrical pickup on the high-impedance sensing node, supply noise,
  or a beat/alias between interference and sampling. The code charges through
  a stated 1 Mohm resistor and holds discharge for 20 ms, close to a 50 Hz
  mains period. This makes mains coupling worth testing, but the log is not
  sufficient to identify 50/60 Hz or assign an interference frequency.
- Interactions between repeated charging, baseline recovery, leakage, wiring,
  and the GPIO input's threshold. Reading LOW before charging is not a
  measurement proving that the capacitor voltage has reached zero.
- Software polling can detect the HIGH transition late if interrupted. GPIO
  charging and the timestamp are also separate software operations. Neither
  interrupt timing nor its contribution to this pattern has been measured.

IQR sorts each batch and treats the middle spread as normal. If many samples
move together, Q1/Q3 and the acceptance range move too; batch 13 accepts all
ten readings despite its elevated average. The 40 us minimum margin only
avoids rejecting normal nearby quantized readings when IQR is small. A tighter
IQR multiplier or a moving average could hide this pattern without determining
the correct physical reading, and smoothing adds lag. A mains notch filter
would require an established interference frequency and actual sample timing.

### Proposed investigation and improvements (not implemented)

1. Hold moisture, sensor position and lead placement constant. Record the power
   source and whether touching/moving leads changes the pattern. Compare a
   low-noise/battery-powered setup with PC USB while retaining a way to log.
2. Substitute a stable reference capacitor for the probe, ideally with short
   leads and a charge time similar to the probe. A remaining pattern points
   toward the measurement circuit, supply or timing rather than changing soil.
   A multimeter reading alone will not reveal a fast charging waveform.
3. Use a scope to observe CHARGE, SENSE and discharge/release timing, the initial
   capacitor voltage, supply ripple, and any periodic voltage at SENSE. Prefer
   a low-capacitance probe because probing a 1 Mohm node can alter the result.
4. Replace RTC-based charge timing with a dedicated high-frequency TIMER, for
   example 1 MHz, after checking ownership/conflicts. Keep Zephyr's RTC for
   scheduling; changing tick-rate/conversion macros alone does not improve the
   measurement clock. A later GPIOTE/PPI-to-TIMER capture can reduce software
   edge-detection latency while preserving the existing SENSE pin. Better
   timing fixes quantization/latency, not analog interference by itself.
5. Test a controlled change to sample spacing or discharge duration and compare
   the pattern. The existing 20 ms hold is already much longer than the observed
   charge times; do not assume extending it is the cure without checking the
   discharge path. Shorter/shielded leads, sound grounding and decoupling may
   be needed if scope/power tests identify interference.
6. If a repeatable analog threshold is needed, consider an external comparator
   or the nRF52840 COMP peripheral. Internal COMP needs an AIN-capable input;
   the current P0.22 SENSE pin cannot simply be reused for it. This would be a
   separate hardware/pin decision. Re-measure calibration endpoints after any
   timing/threshold/charging change.

Only this documentation was changed for this investigation. No firmware,
filter, pins, charging delays or dependencies were changed, and no builds or
new hardware measurements were run. The issue remains open.

References: [Zephyr kernel timing](https://docs.zephyrproject.org/latest/kernel/services/timing/clocks.html),
[nRF52840 TIMER](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/timer.html),
and [nRF52840 COMP](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/comp.html).

## 8. Full-water probe test (2026-12-02, investigation continues)

The user reported placing the capacitive probe completely in water and provided
`sensor_debug` batches 4969..5023. The acquisition setup is still ten raw charge
times every two seconds, 1.5 x IQR, minimum margin 40 us, provisional dry=30 us
and wet=1450 us. All supplied batches have acquisition/filter status 0. The
exact immersion time, power source, water conditions and whether only the
insulated sensing area was immersed were not established.

| Batch | Uptime ms | Accepted | Filtered average us | Relative percent |
| --- | --- | --- | --- | --- |
| 4969 | 9936595 | 10 | 1012 | 69 |
| 4971 | 9940590 | 10 | 689 | 46 |
| 4973 | 9944593 | 10 | 954 | 65 |
| 4974 | 9946597 | 10 | 1372 | 94 |
| 4975 | 9948597 | 10 | 1375 | 94 |
| 4990 | 9978597 | 10 | 1394 | 96 |
| 4992 | 9982597 | 7 | 1394 | 96 |
| 5000 | 9998597 | 10 | 1372 | 94 |
| 5010 | 10018597 | 10 | 1351 | 93 |
| 5016 | 10030596 | 10 | 1320 | 90 |
| 5023 | 10044597 | 10 | 1339 | 92 |

After batch 4974, a roughly 98-second segment has averages 1320..1394 us
(90..96%), compared with the earlier log's repeated 789..1116 us swings.
It reaches 1394 us, then gradually trends lower, with smaller fluctuations.
The full-water trace is substantially more stable over this segment, but it
has not reached a proven steady baseline. The first batches may contain an
immersion/settling transition; without the immersion timestamp they cannot be
classified confidently as such.

Most later batches accept all ten samples, yet the average still drifts. For
example, batch 4974 contains
`1403,1403,1342,1342,1342,1342,1312,1373,1403,1464` (average 1372 us), while
batch 5016 contains
`1281,1281,1281,1251,1281,1312,1373,1373,1373,1403` (average 1320 us).
The 30/31 us quantization remains. A multi-sample shift is not an isolated
outlier, so further tightening IQR is not justified by this evidence alone.

The result is consistent with the signal being affected by the probe's physical
environment, settling, leakage or electrical coupling, but does not identify
which. Full immersion can change more than capacitance, especially grounding
and leakage paths. Water contacting unsealed pads/connectors/electronics would
introduce another variable; it must not be interpreted purely as capacitance.
This observation does not prove or rule out incomplete discharge. A LOW SENSE
value establishes a digital threshold state, not a measured zero-volt baseline.

The displayed 90..96% is not evidence that water is only partly wet. It is the
linear result of provisional endpoints. For example,
`100 * (1372 - 30) / (1450 - 30)` truncates to 94%. Do not replace the wet
endpoint from one transient peak or average before resolving timing/stability.

Next tests, with no implementation changes yet:

1. Keep depth, probe position, leads, water and power constant for several minutes;
   note the exact time of moving into/out of water. Confirm which portions are
   waterproof and immersed. Look for settling versus a repeating cycle.
2. Compare the existing 20 ms discharge hold with a 100 ms hold, leaving release
   delay and the two-second batch interval unchanged. Separately test release
   delay only if needed. Timing changes also change interference sampling, so
   improvement alone would not prove discharge was incomplete.
3. Use a scope to check capacitor baseline during discharge and any recovery
   during the 10 us release delay. A fixed reference capacitor and the proposed
   high-resolution TIMER can separate probe/environment effects from timing.

No sensor code, calibration, filter, delay or build was changed for this entry.

## 9. Longer-discharge comparison trial (2026-12-02, results pending)

At the user's request, `sensor_debug` commit `b026e12` increases only
`DISCHARGE_HOLD_MS` from 20 ms to 100 ms in `firmware/src/moisture.c`.
The release delay remains 10 us, ten samples are collected per batch, the
IQR/minimum-margin filter and calibration are unchanged, and batches still use
two-second start-to-start deadlines. Ten discharge holds now total about one
second per batch instead of 200 ms, plus charging and other overhead.

Compare full-water readings under the same depth, position, power and wiring
conditions as section 8. Record raw readings, accepted counts and average drift.
Reduced drift would support further investigation of discharge/recovery, but
would not alone prove incomplete discharge: the longer interval also changes
the phases at which interference is sampled. No improvement would likewise
not establish a zero-volt baseline without voltage measurements.

This trial is confined to `sensor_debug`; network firmware branches retain
their 20 ms discharge hold. No build or new hardware test was run by the agent.

## 10. Reported 100 ms discharge results (2026-12-02)

The user supplied `sensor_debug` batches 4..39 after the 100 ms discharge trial,
approximately 7.38..77.38 seconds uptime. This follows the full-water test;
whether all physical/power conditions remained identical was not independently
verified. The final line is truncated after `moisture_`, but its average and
accepted count are visible. All visible acquisition/filter statuses are zero.

Across these 36 batches, filtered averages span 1315..1345 us (30 us
peak-to-peak), versus 1320..1394 us (74 us peak-to-peak) in the earlier full-water
post-transition segment. These are different-length observation windows and
not a controlled statistical comparison. The displayed percentages are 90..92%
in the complete lines. Accepted counts range from 8 to 10. Raw values span
1220..1434 us and retain the RTC's 30/31 us quantization.

| Batch | Uptime ms | Accepted | Average us |
| --- | --- | --- | --- |
| 4 | 7383 | 8 | 1326 |
| 9 | 17380 | 9 | 1315 |
| 10 | 19380 | 9 | 1345 |
| 19 | 37380 | 10 | 1339 |
| 25 | 49381 | 10 | 1342 |
| 31 | 61380 | 10 | 1333 |
| 38 | 75381 | 9 | 1318 |
| 39 | 77380 | 9 | 1321 |

The earlier broad wave is not apparent in these filtered averages. However,
there is still an ordered within-batch pattern: readings generally rise toward
the middle and fall near the end. For example, batch 20 is
`1281,1312,1342,1373,1373,1342,1403,1342,1312,1281`; all ten are accepted and
the average is 1336 us. Averaging a similarly shaped waveform across a longer
acquisition window can itself stabilize batch means. Ten 100 ms discharge
holds span about one second, compared with about 200 ms at the previous setting.

The result supports keeping 100 ms as the current debug trial and investigating
discharge/recovery, but does not prove that residual charge caused the original
variation. Different sampling phases or averaging of periodic interference can
also explain improvement. Continue several minutes under fixed conditions,
then alternate 20/100 ms under the same conditions or measure the baseline with
a scope. The next timing improvement remains a high-frequency measurement
counter, separately from any decision on filtering or calibration.

No additional source/configuration changes or builds were made for this entry.
The 100 ms hold remains confined to `sensor_debug`; network branches are unchanged.

## 11. Network-node overnight trial (2026-12-02, results pending)

At the user's request, the 100 ms discharge hold is now also applied to
`nrf_moisture_node` in `firmware/src/moisture.c`. Sections 9-10 describe the
earlier debug-only scope; this entry supersedes that scope for the network node.
The experimental `sensor_node` branch remains unchanged at 20 ms.

Only the discharge hold changes from 20 ms to 100 ms. The 10 us release delay,
ten-sample batch, IQR filter/minimum margin, calibration endpoints, 10 ms charge
timeout, sensor-owned reporting interval, handshake and retries are unchanged.
Ten discharge holds take about one second per batch instead of 200 ms; the
five-minute start-to-start reporting schedule remains intact. No collector
change is required.

The user will build/flash and collect overnight readings. Compare long-term
average/percentage drift, failed batches and any repeated waveform while
keeping probe depth, position, leads, water and power constant. Network DATA
contains only the filtered average and percentage, so those logs alone cannot
show individual raw outliers or accepted counts. Results remain pending; no
build or overnight test was run by the agent.

## 12. Broad variation returns in soil (2026-12-02, unresolved)

After the 100 ms discharge trial, the user supplied a two-second debug-console
trace (batches 138..219, approximately 275..437 seconds uptime) and reported
that the high/low pattern returns on placing the probe in soil. This is debug
raw output, not the five-minute overnight network log. A separate firmware
build identifier and physical test conditions were not included. Both current
sensor branches have a 100 ms hold, but the log alone does not establish the
flashed setting.

Filtered averages span 892..1433 us (60..98% under the provisional endpoints).
Outside the large excursion group at batches 155..160, averages still range
915..1256 us. Raw readings span 427..5004 us. All supplied acquisition/filter
statuses are zero: the GPIO reached HIGH within the configured timeout, which
does not establish the physical accuracy of those readings.

Examples of ordered variation and filter behavior:

- Batch 139: `1678,1251,1068,1068,946,946,946,946,946,885`; nine accepted,
  average 1000 us.
- Batch 142: `1251,1312,1312,1342,1708,1312,1098,1068,976,915`; nine
  accepted, average 1176 us. An elevated feature moves through sample positions
  across successive batches, consistent with a time-dependent disturbance.
- Batch 156: `1251,3204,5004,1159,1037,793,701,732,732,732`; eight accepted,
  average 892 us. The two large values are excluded.
- Batch 159: `732,549,488,427,671,1007,1434,2044,1953,3631`; all ten accepted,
  average 1293 us. Sorted Q1=549 and Q3=1953 give IQR=1404 and margin=2106 us;
  bounds -1557..4059 include 3631 us. This illustrates the limitation of a
  within-batch IQR filter when much of the batch has a broad distribution.

The longer discharge did not universally remove the variation. The steadier
full-water segment must not be generalized into proof that the original issue
was fixed or that incomplete discharge was the sole cause. Soil/contact,
ground-reference or electrical-coupling changes are hypotheses, not established
causes. The 100 ms hold also changes sampling phases and does not prove a
zero-volt baseline. Residual charge, periodic pickup and timing effects still
need controlled tests. High-resolution timing would remove RTC quantization,
but it cannot by itself eliminate an analog disturbance of this magnitude.

The user clarified that the probe was not touched during the supplied readings
and provided an extended trace through batch 219. Persistent variation therefore
cannot simply be attributed to handling. Physical moisture/power/grounding were
not independently measured. Accepted counts in the extended trace span 6..10.

A particularly strong repeat occurs at batches 188 (375378 ms) and 200
(399378 ms), 24 seconds apart. Both have exactly the same raw sequence:
`1251,1159,1525,1068,1007,1007,946,946,946,946`, with nine accepted and average
1030 us. Other nearby traces have similar shapes with small changes. This
supports a periodic disturbance or repeatable acquisition interaction rather
than purely isolated random outliers. It does not establish a fixed frequency,
mains origin or purely software cause; RTC quantization also makes exact value
matches more likely. The earlier conclusion that 100 ms universally stabilizes
the sensor is not supported by this longer soil test.

Next controls: hold depth/soil/lead placement and supply fixed after releasing
the probe, record exactly when it is touched/moved, then substitute a stable
reference capacitor and compare power/grounding conditions. Use a scope to
measure discharge baseline and the charging ramp before choosing more filtering
or further discharge changes. Do not select a soil-specific threshold or reject
all readings above the provisional wet endpoint; doing so could hide a real
signal or a circuit problem.

Only documentation changed for this update. No build, filter, GPIO, calibration
or timing changes were made.

## 13. Direct COM13 capture with a 100 nF reference (2026-12-04)

The user replaced the probe with a stated fixed 100 nF capacitor and authorized
direct observation of COM13 using the saved code settings. The checkout was
`sensor_debug` with an existing user edit increasing `TIMEOUT_US` from 10000 to
100000. `DISCHARGE_HOLD_MS` was 100, release delay 10 us, ten samples per batch,
and the batch interval 2000 ms. That timeout edit was preserved uncommitted; it
was not applied to the committed network firmware or bundled into this entry.
No build, flash, reset or source modification was performed for this test.

A read-only serial capture used the existing Python/pySerial installation,
115200 baud and DTR active, matching the monitor. Capture ran for 90 seconds.
One old buffered batch (146, uptime 292213 ms) arrived before the new console
banner; it was retained in the raw log but excluded from fresh-sample statistics.
Fresh batches 188..231 span uptime 376204..462202 ms, about 86 seconds.

| Metric | Fresh capture result |
| --- | --- |
| Batches / raw readings | 44 / 440 |
| Acquisition failures / failed samples | 0 / 0 |
| Raw range | 84228..84838 us |
| Raw mean / population standard deviation | 84677.46 / 59.96 us |
| Filtered-average range | 84646..84740 us |
| Mean of filtered batch averages | 84682.07 us |
| Filtered-average population standard deviation | 18.43 us |
| Filtered-average peak-to-peak / mean | 0.111% |
| Accepted readings per batch | 7..10 |
| Mean of first ten / last ten batch averages | 84702.9 / 84671.1 us |

Representative fresh batch 189:

```text
uptime=378202 ms batch=189 status=0 us=84747,84716,84686,84686,84686,84686,84686,84686,84838,84747 valid=10 accepted=10 filter_status=0 average_us=84716 moisture_pct=100 LED=heartbeat running
```

The logged last batch (231) averaged 84667 us. The 100 nF capture is much
steadier in relative terms than the supplied soil traces; it does not show a
comparable large repeating excursion over this window. A small drift remains,
and the 30/31 us RTC quantization is still visible. This finite capture does
not establish overnight stability or eliminate all periodic components.

With a nominal 1 Mohm charging resistor and 100 nF, RC is 100 ms. A measured
threshold-crossing time around 84.7 ms is compatible with an RC charge ramp;
the actual time also depends on the GPIO switching threshold, component values
and initial voltage. A time constant is not necessarily the time to GPIO HIGH.
Ten 100 ms discharge holds plus ten approximately 84.7 ms charges occupy about
1.85 seconds before other overhead, leaving limited room in a two-second batch
period. These readings fit the 100 ms user-selected charge timeout.

The displayed moisture percentage is always 100 because the old wet endpoint
is only 1450 us. It is just clamping and has no moisture/calibration meaning
for this reference-capacitor test. Evaluate raw times and their averages.

Important limitation: the probe previously crossed its threshold near 1 ms,
whereas this reference takes about 85 ms. Longer charging changes sensitivity
to interference and relative timing errors. Therefore a stable 100 nF test does
not prove the probe is defective, prove complete discharge, or clear all
software/timing issues at the original timescale. A next useful control is a
fixed capacitor around 1..2 nF, chosen to produce a charge time closer to the
soil probe while retaining the same timing and physical wiring. Compare that
result before selecting a filter or changing the charging circuit.

Local capture artifacts (ignored build directory, not committed):
`build/diagnostics/com13_100nf_20261204.log` contains the received console text;
`build/diagnostics/com13_100nf_20261204.json` contains fresh rows and statistics.
These are diagnostic artifacts, not a firmware build. Only this documentation
was changed and committed. Serial access was closed after capture.

## 14. Small fixed-capacitor comparison (2026-12-04)

The user connected a capacitor described as smaller than 1 nF, then clarified
that it should be approximately 100 pF. Its value was not independently measured.
A second 90-second COM13 capture used the same saved settings: 100 ms discharge,
10 us release, 100000 us timeout, ten readings per two-second batch. The user's
timeout edit remains uncommitted and unchanged.

Fresh batches 27..71 contained 450 successful raw readings, all exactly 213 us.
All ten samples were accepted in every batch; all batch averages were 213 us.
No comparable large soil waveform appeared during this capture. However, 213 us
is the floored value of seven 32768 Hz RTC ticks. Zero displayed variation does
not establish zero analog variation: the 30.5 us timing quantum is about 14% of
this measured duration. The displayed 12% uses unrelated provisional moisture
endpoints and is not meaningful for this test capacitor.

Together with the stable 100 nF capture, this supports repeatable measurement
of fixed capacitors at the available resolution, but does not prove a defective
probe or exclude timing/wiring effects with the actual probe. The references
are on either side of the probe's roughly 1 ms charging duration, not a precise
match. Capacitor tolerance, pin/input capacitance and wiring affect the small
reference; do not infer its true capacitance from 213 us alone.

Next isolate wiring: put the reference capacitor at the far end of the same
probe leads, keeping lead length, placement, supply and grounding unchanged.
If that is stable but the stationary probe still varies, investigate probe/soil
coupling, leakage and shielding. If it varies too, investigate wiring/power and
the acquisition path. A 1..2 nF reference would more closely match the probe's
timescale. A high-frequency TIMER remains a separate proposed improvement to
measurement resolution; further IQR tightening is not the next diagnostic step.

Artifacts: `build/diagnostics/com13_sub1nf_20261204.log` and the matching `.json`
under the ignored build directory. Serial access was closed when capture ended.
No source changes, build or flash were performed; only these notes were added.

## 15. Claimed 1 nF replacement fails to reach HIGH (2026-12-04)

The user installed a stated 1 nF capacitor and increased the local debug timeout
to 150000 us. A 15-second COM13 capture confirmed that the running firmware
reports `Sensor did not reach HIGH within 150000 us`. Complete fresh batches
25..27 had all ten readings -1, status -5, valid/accepted counts zero, and no
average/percentage. Thus this is a failure before filtering, not IQR rejection
or merely a source setting that was never flashed. The local user edit was
preserved uncommitted. No firmware changes or builds were made by the agent.

For unchanged R, threshold and wiring, a true 1 nF reference would charge much
faster than the previously working 100 nF reference: scaling its roughly
84.7 ms result gives roughly 0.85 ms, not over 150 ms. This is an approximate
comparison, not a component measurement. More timeout is not the next fix.
Check capacitor value/marking, misplaced breadboard connections, the 1 Mohm
charge path, accidental shorts/leakage and whether discharge is actually
released. Reinstall a previously working reference without changing other
wiring to distinguish component placement from a broader circuit change.
Standard three-digit markings: 102 = 1 nF, 104 = 100 nF, 105 = 1 uF.

All-timeout batches spend about 1.5 seconds charging plus one second discharging.
They miss the next two-second deadline and the observed completed batches are
about four seconds apart. This is consistent with the existing skip-missed-
deadlines behavior, not a new sampling schedule. Scope CHARGE/SENSE/discharge
control if replacement checks do not isolate the fault.

Capture artifact: `build/diagnostics/com13_1nf_timeout_20261204.log` (ignored).
The serial port was closed after capture; no background reader remains.

## 16. High-resolution debug timing trial (2026-12-04, results pending)

The user reattached the probe and requested 1 MHz measurement timing, a
one-second batch interval and a reset charge timeout. Ten 100 ms discharge
holds cannot fit in one second once charging/overhead is included; the user
explicitly approved reducing each discharge hold to 50 ms.

`sensor_debug` commit `3d4234f` implements:

- `firmware/app.overlay`: enable the dedicated 32-bit TIMER2 counter, with
  prescaler 4 (16 MHz / 16 = 1 MHz). The board's TIMER2 was disabled by default;
  this debug image does not run Bluetooth or the Thread radio.
- `firmware/prj.conf`: enable `CONFIG_COUNTER=y`. The pinned Nordic counter
  driver is selected from the enabled devicetree timer node.
- `firmware/src/moisture.c`: replace RTC cycle timestamps/conversion with
  Zephyr counter reads at one tick per microsecond. Validate device readiness,
  1 MHz frequency and 32-bit range. Start/stop the timer around each charge,
  with cleanup on success, read error and timeout. Reset `TIMEOUT_US` from the
  user's temporary 150000 us setting to 10000 us. Set discharge hold to 50 ms.
- `firmware/src/main.c`: one-second start-to-start batch deadlines and a banner
  identifying the timer, discharge hold and timeout. Missed deadlines are still
  skipped; there is no guarantee of timing under arbitrarily long interruptions.

The 10 us release delay, GPIO pins, ten samples, filtering, 40 us minimum margin
and provisional calibration endpoints are retained. The RTC still handles
Zephyr scheduling; the system tick frequency is not changed. Each batch spends
about 500 ms discharging plus charging time (about 100 ms if all ten time out),
leaving room in the one-second target under normal operation.

This changes timestamp resolution, not the GPIO threshold or edge-detection
method: input is still polled. Interrupt latency and GPIO/counter API overhead
can still affect readings. Hardware GPIOTE/PPI capture is not implemented.
Because discharge and batch cadence also change, a changed waveform cannot be
attributed solely to the timer without further controlled comparisons.

The 100 nF reference's previous approximately 85 ms charge time exceeds the reset
10 ms timeout and would now fail by design. Recheck probe raw readings before
adjusting calibration. The network branch keeps its existing RTC measurement,
100 ms discharge and five-minute reporting; only the debug firmware changes.

Static checks verified the pinned counter API names, TIMER2's 32-bit capability,
removal of RTC measurement reads and unchanged filtering/conversion code.
No build, flash or post-change serial test was run by the agent. The user must
reconfigure/build (prefer a clean build for the new overlay), flash and supply
new readings before this trial can be evaluated.

## 17. First high-resolution probe run times out (2026-12-04)

After the user-run build/flash, the supplied console shows ten failed readings
per batch, `Sensor did not reach HIGH within 10000 us`, acquisition status -5
and no filtered average (`filter_status=-61`). Batch 42 completes at 41960 ms.
This is a measurement failure before filtering, not an outlier decision.

Read-only inspection of the generated build confirms `CONFIG_COUNTER=y`,
`CONFIG_COUNTER_NRF_TIMER=y`, and TIMER2 enabled with 32-bit capability and
prescaler 4. The system RTC remains 32768 Hz as intended. No timer-read/start
error is reported in the supplied excerpt. This verifies build configuration,
not the actual charging waveform or timer accuracy on hardware.

The earlier 1 nF replacement already failed with 150000 us before the timer
change, so neither the new timer nor insufficient timeout can be assumed to be
the sole cause. The next controlled check is to reconnect the previously working
approximately 100 pF reference in exactly the same circuit under this new
firmware. If it also times out, examine the new timer/charging behavior as well
as connections; if it works while the probe fails, inspect the probe path and
actual threshold-crossing voltage. The 100 nF reference is not suitable for
this check because its earlier 85 ms charge exceeds the reset 10 ms timeout.
Scope CHARGE, SENSE and discharge gate if needed. No further code changes,
timeout increase, build or serial capture were performed for this entry.

## 18. Stated 10 nF reference also times out (2026-12-04)

The user reports the same failure after connecting a stated 10 nF capacitor
with the new 1 MHz firmware and 10000 us timeout. No fresh raw capture was taken
for this report. Scaling the earlier 100 nF result suggests about 8.5 ms, close
to the timeout; component tolerance, threshold or connections may change that
estimate. This reference therefore does not conclusively demonstrate a timer
fault or a hardware fault.

The pinned Zephyr Nordic counter driver starts the TIMER with START, captures
its value into a CC register on reads and stops with SHUTDOWN (or STOP/CLEAR on
other devices). The source review alone did not identify a confirmed defect.
Before further timeout increases or hardware changes, propose a one-time
three-round start/read/known approximately 1 ms wait/read/stop diagnostic. Print
the measured tick difference for each round, including after stop/start, to
check actual progression rather than relying solely on the configured frequency.
Optionally print TIMER mode/prescaler/bit width. Do not equate 1 us timer
resolution with guaranteed GPIO timestamp accuracy.

No diagnostic implementation or measurement changes were made without approval.

## 19. Previously working 100 nF reference fails with new timer (2026-12-04)

The user reconnected the previously working 100 nF reference and raised the
local debug timeout to 100000 us. A short 12-second COM13 check confirmed
`Sensor did not reach HIGH within 100000 us`, with all ten samples failing in
complete batches 25..30 (uptime 49885..59882 ms, about two seconds apart).
The counter start/read readiness checks do not report an error. This failure
at the previously successful reference value/time allowance makes verification
of the new timing/charging path a priority before attributing the issue to the
probe or requesting further component swaps. The discharge hold is now 50 ms,
so the setup is not identical to the earlier 100 ms hold.

The banner incorrectly still says `timeout=10000 us`: that text was hardcoded
when the timer trial was added. Actual timeout-error messages use the edited
100000 us constant. This is a logging defect, not evidence that the shorter
timeout is being used. Proposed diagnostic work should derive displayed timing
settings from the same constants rather than duplicating them in main.c.

Next proposed checks are the approximately 1 ms timer progression test across
stop/start cycles, and CHARGE/DISCHARGE/SENSE GPIO return values/readback during
charging. If those are correct, inspect the ramp and discharge-release voltage
with a scope. Neither a timer defect nor a hardware fault is confirmed. No
measurement source changes were made; the user's timeout edit remains local.
Serial access was closed after the short check.

## 20. Timer/GPIO diagnostic build (2026-12-04, results pending)

With user approval, `sensor_debug` commit `4c7ca8e` adds a one-time three-round
TIMER2 sanity check. Each round starts, reads, waits with `k_busy_wait(1000)`,
reads and stops. It stores API return codes, tick difference, an independent RTC
elapsed-time estimate, and actual TIMER2 prescaler/mode/bitmode register values.
Expected elapsed ticks and RTC microseconds are near 1000, with allowance for
interrupts, API overhead and RTC quantization. Register values should remain
prescaler=4, mode=0 (timer), bitmode=3 (32-bit) through stop/start cycles.
This is not a precision frequency measurement or a confirmed fix.

The test runs once after GPIO/timer readiness and initialization, while charging
and discharge outputs are LOW. Results are saved until a terminal opens and
replayed when it opens again, without rerunning the test. The first sample of
each batch also saves up to three GPIO snapshots: after discharge, after release,
and at HIGH or timeout. Saved output command return codes, CHARGE/DISCHARGE
output latches and SENSE input are printed only after the batch.

Expected output latch pairs are 0/1 during discharge, 0/0 after release and 1/0
while charging ends. Output pins may have disconnected input buffers, so these
are explicitly output-latch reads, not proof of actual capacitor/pin voltages.
Additional snapshot reads introduce small overhead in the first sample; no
diagnostic printing occurs while that sample is charging. Missing stages may
indicate an earlier return path. GPIO command failures are reported rather than
silently inferred from the configured pin values.

The banner now obtains discharge, release, timeout and timer-frequency settings
through `moisture_get_timing()`, using the actual measurement constants. The
user's current 100000 us timeout is preserved and included in this debug commit;
50 ms discharge, 10 us release, one-second target interval, filtering and
calibration remain as configured. At this timeout, failing batches can take
about 1.5 seconds and skip to the next available one-second deadline.

Static checks verified pinned HAL accessor declarations, no printing in saved
timer/GPIO capture helpers, unchanged filter/conversion code and the shared
banner settings. No build, flash or post-change serial test was run. After the
user builds/flashes, collect the three `Timer diag` lines and `GPIO diag` stages
before choosing a timer, GPIO or analog-circuit fix. Network firmware is not
modified by this diagnostic build.

## 21. Direct timer/GPIO diagnostic results (2026-12-04)

A 15-second COM13 capture of the user-flashed diagnostic build confirmed the
actual banner timeout of 100000 us and repeated all-timeout batches 18..23
(uptime approximately 35881..45875 ms). No settings were changed during capture.

The saved timer self-test reported:

| Round | TIMER2 ticks for requested 1 ms | RTC elapsed us | Prescaler | Mode | Bitmode |
| --- | --- | --- | --- | --- | --- |
| 1 | 1185 | 1159 | 4 | 0 | 3 |
| 2 | 1002 | 1007 | 4 | 0 | 3 |
| 3 | 1003 | 1007 | 4 | 0 | 3 |

All start/read/stop return codes were zero. The first wait was longer on both
clocks; the data does not show a factor-of-16 frequency error or failure after
stop/start. Results support the intended 1 MHz counter progression at this
timescale. This does not establish exact edge-detection accuracy.

Repeated first-sample GPIO snapshots had all output-command return codes zero:

| Stage | CHARGE output latch | DISCHARGE output latch | SENSE input |
| --- | --- | --- | --- |
| discharge | 0 | 1 | 0 |
| released | 0 | 0 | 0 |
| timeout | 1 | 0 | 0 |

Thus output commands/latches follow the intended sequence, but SENSE is still
LOW at the reported 100 ms timeout. This is not a filtering failure. The
diagnostics cannot establish voltages at external pins, resistor continuity,
MOSFET release or capacitor connections. A correct output latch is not a
voltage measurement. Check the actual CHARGE pin, DISCHARGE gate and SENSE ramp
with a scope/logic analyzer and common ground. A multimeter can average these
pulses and should not be interpreted as their HIGH-state voltage. A separately
approved slower GPIO test could hold states long enough for a multimeter if no
scope is available. Do not select another timer/timeout change without evidence.

Artifact: `build/diagnostics/com13_timer_gpio_20261204.log` (ignored). Serial
access was closed after capture. No firmware changes, build or flash occurred.

## 22. Restore the earlier working setup for comparison (2026-12-04)

The user requested returning to the previous timer and settings to isolate the
regression. On `sensor_debug`, the pre-TIMER2 implementation from `b026e12` was
restored, retaining the 100000 us timeout used in the successful 100 nF capture.
It uses `k_cycle_get_32()`/RTC conversion, a 100 ms discharge hold, a 10 us release
delay, ten samples and two-second start-to-start batch deadlines. TIMER2's
`app.overlay`, the counter enable option and temporary timer/GPIO diagnostics
were removed. Pins, filter and provisional calibration are unchanged.

A static comparison confirms the measurement source matches `b026e12` exactly
apart from the retained timeout (100000 rather than that commit's 10000 us).
The user must perform a clean rebuild to discard cached overlay configuration,
then flash and repeat the same reference-capacitor test without changing wiring.
No build, flash or post-rollback serial capture was performed by the agent.

This restores several settings together to recover a known baseline. If the
reference works again, it does not alone identify which change caused the
failure. A next controlled trial would change only the measurement timer while
keeping the 100 ms discharge and two-second interval. If the restored baseline
still fails, investigate wiring/component and electrical state independently
of the timer trial. Network firmware is unchanged by this rollback.

## 23. Final firmware rollback; retain all investigation history (2026-12-04)

At the user's request, both affected branches' file contents were restored to
their pre-December 4 state using new rollback commits, without rewriting Git
history. `sensor_debug` rollback `5f14018` matches `b026e12`: RTC-based charge
timing, 100 ms discharge hold, 10 us release delay, two-second batch interval
and 10000 us charge timeout. TIMER2 and temporary diagnostics are absent.
Filtering, pins and calibration retain their earlier values. No build or flash
was run, so restoring the repository alone does not change firmware on the board.

The initial rollback also removed today's debugging notes (`676e9b6`). The user
clarified that all investigation records must be retained. Entries 13..22 are
therefore restored here, including the fixed-capacitor tests, timer trials,
failures, diagnostic observations and earlier rollback. They are historical
records, not instructions describing the currently restored debug firmware.
Future source rollbacks should preserve this log and append what was reverted.
This documentation correction does not change either branch's firmware.

## 24. Original probe still fails after rollback (2026-12-04)

The user reports restoring the previous hardware wiring. An eight-second COM13
check confirms the old-style debug banner and repeated `Sensor did not reach
HIGH within 10000 us`; complete fresh batches 28..31 have all ten samples -1.
The active firmware source matches the pre-today baseline `b026e12` and uses
RTC measurement, 100 ms discharge and two-second batches. The user clarified
that the actual moisture probe is connected and test-capacitor wiring removed.

The 100 nF reference needed about 85 ms and could not work with the restored
10 ms timeout, but that does not explain the present probe failure: earlier
probe measurements were near 1 ms. The failure remains open. Do not equate
restored source or software output latches with verified external pin voltages.
The next step is checking the CHARGE output, SENSE node and MOSFET discharge
release electrically. A slow, explicitly approved GPIO state test may help if
only a multimeter is available; increasing timeouts again is not a diagnosis.

No measurement changes, build or flash were performed for this check. COM13 was
closed after capture. The probe's physical condition/wiring was user-reported,
not independently measured by the agent.

## 25. Slow GPIO test for multimeter checks (2026-12-04, readings pending)

The user reports the same failure with flashed `nrf_moisture_node` and says the
controller/probe wiring passes their checks. They have a multimeter and approved
a slow GPIO test. Correct continuity or output latches alone do not establish
charging/discharging voltages under operation; no component fault is confirmed.

The new test is implemented separately on `sensor_debug` in
`firmware/src/moisture_gpio_test.c/.h`. The application Kconfig switch
`CONFIG_MOISTURE_SLOW_GPIO_TEST=y` currently enables it. Main enters this loop
after LED setup, replacing normal sampling; CMake includes the test source only
when enabled. No changes were made to `moisture.c` measurement/filter logic.

The three states repeat for 15 seconds each:

| State | P0.20 CHARGE expected | P0.24 DISCHARGE expected | SENSE P0.22 |
| --- | --- | --- | --- |
| DISCHARGE | 0 V | VDD | Near 0 V |
| RELEASED | 0 V | 0 V | Should remain LOW after discharge |
| CHARGING | VDD | 0 V | Should rise toward VDD with a working charge path |

The meter uses DC volts, black lead to common circuit ground, and red lead to
one listed point at a time. VDD is the actual logic supply, normally around
3.3 V. Compare CHARGE at the GPIO and resistor input, then the resistor output/
capacitor/SENSE node and MOSFET gate. The terminal prints commanded states,
seconds remaining and a digital SENSE reading, not voltage measurements.

State transitions turn CHARGE LOW before changing discharge. GPIO command
errors stop the loop and request CHARGE LOW/discharge HIGH. States continue
cycling without an open terminal; the current stage is announced upon opening
the monitor. No normal LED heartbeat, charge times or percentages run in this
mode. Set the config option to `n`, rebuild and flash to restore sampling.

The user must build/flash `sensor_debug` for this test; the network image is
unchanged. Static diff/route checks passed; no build, flash or multimeter
measurements were performed by the agent. Record the three measured voltages
for each state before choosing a circuit or firmware fix. All prior debugging
history is retained.

## 26. SENSE remains near ground in slow test (2026-12-04)

The user reports the slow GPIO states work as expected except SENSE, which
does not rise and measures approximately 0.1..0.2 mV (explicitly millivolts, not
0.1..0.2 V), mostly noise. Exact CHARGE/DISCHARGE voltages were not supplied.
During a 15-second CHARGING hold, this localizes the next investigation to the
physical charge/SENSE path: the expected ramp is not present at the measured
point. It is not evidence that more IQR filtering or a different timer fixes it.

Next isolate the circuit, powering off before changing connections:

1. During CHARGING, measure both ends of the charging resistor relative to the
   same circuit GND, not only P0.20. Verify the CHARGE-side resistor terminal
   receives the expected supply voltage. If it does not, inspect that connection.
2. Disconnect only the probe, leaving the resistor/SENSE junction and GPIO input
   connected. Reapply power and observe the CHARGING state. If SENSE now rises,
   investigate the probe, its leads and leakage/shorts at exposed terminals.
3. If it stays near ground, isolate the discharge MOSFET's drain from the SENSE
   junction and repeat. If that releases the node, check MOSFET pinout/orientation,
   wiring and drain-source faults. If the node is still low, check the resistor
   and sense-node wiring/input for an open charge path or ground clamp. Measure
   resistor value with power off, isolating a lead if parallel paths affect it.

These are proposed isolation tests, not completed findings or a confirmed faulty
part. No source changes, build, flash or agent voltage measurements were made.

## 27. Probe disconnected; SENSE still near ground (2026-12-04)

During the slow CHARGING state, the user measured about 3.3 V at one charging-
resistor terminal and almost zero at the SENSE-side terminal. After disconnecting
the moisture probe, the same resistor voltages and low SENSE reading remained.
This verifies supply voltage at the resistor input and shows that the probe
alone does not explain the low node. It does not distinguish an open resistor/
connection from a ground clamp downstream.

Next proposed isolation: power off, disconnect the discharge MOSFET from the
SENSE junction, keeping the resistor and controller SENSE input connected, then
power on and observe CHARGING. A rise would implicate the discharge branch;
check MOSFET pinout/orientation, wiring and leakage/shorts. Continued low voltage
would require checking resistor continuity/value (power off, one lead isolated
if necessary), node wiring and the GPIO input. Do not bypass the resistor or
assume a failed part before this isolation. Firmware and settings are unchanged.

## 28. Schematic review: Q1 pin mapping concern, withdrawn (2026-12-04)

The user supplied `Screenshot 2026-12-04 171213.jpg`. It shows R1=1 Mohm from
CHARGE to the common sense/capacitor/discharge junction, R3=1 kohm from that
junction to controller SENSE, Q1 marked 2N7002K, and a 470 kohm gate pulldown.
Selectable reference capacitors share a ground rail and attach through jumpers.

The agent initially misread Q1's terminal numbering and suggested source/drain
reversal. The user corrected this: pin 2/source connects to GND and pin 3/drain
to the sensing junction. The reversal claim is withdrawn; it is not a confirmed
schematic fault. The manufacturer's 2N7002K SOT-23 pin assignment is
1=gate, 2=source, 3=drain. A conventional N-channel low-side discharge circuit
requires pin 2/source at GND and pin 3/drain at the sensing junction. Confirm
the actual manufacturer/package, symbol-to-footprint mapping and physical
wiring before correcting anything: the screenshot alone does not establish how
the assembled circuit is connected.

Reversed source/drain could cause diode conduction in principle, but the user's
correction means it is not the reported connection here. Do not change the
pinout based on the agent's mistaken image reading. Isolating the discharge
branch remains a useful test for leakage, shorts or another path holding the
node low; no failed component has been identified.

Also verify capacitor selection: only the intended reference jumper should be
closed, along with the common bank connection. Multiple selected capacitors
are in parallel and add. This alone would not explain a node staying at ground
through a full 15-second CHARGING hold. R3's two sides are distinct measurement
points; a fault/clamp on the controller SENSE side can load the common node
through that resistor. Neither the circuit nor firmware was changed for review.

Source: [Vishay 2N7002K datasheet, pin assignment](https://www.vishay.com/docs/71333/2n7002k.pdf).

## 29. Removing Q1 releases the sensing node (2026-12-04)

The user completely removed the discharge MOSFET and reports that SENSE now
goes HIGH during the slow CHARGING state. Earlier, disconnecting only the probe
did not release the node. This isolates the low-node behavior to the removed
MOSFET/discharge branch or its associated connections, rather than identifying
a timer/filter fix. Exact voltages and whether a probe/reference remained
connected during this isolation were not supplied.

Do not yet label Q1 defective: verify the actual part/package and wiring, check
drain-source shorts/solder bridges, and measure gate-to-source voltage when
reinstalled. Correct schematic orientation does not establish component health
or actual VGS. The earlier reversal claim remains withdrawn.

With power removed and Q1 out of circuit, short gate to source before a
drain/source resistance or diode check to avoid stored gate charge falsely
turning the channel on. An ordinary diode/resistance test is only a gross-fault
check; it does not quantify microamp leakage under operating voltage. Replacing
Q1 with a verified device is another useful controlled comparison. The normal
charge-time routine cannot be validated with its discharge device removed.
No firmware changes or agent electrical measurements were made.

## 30. Replacement Q1 allows charging; cause of old behavior unproven (2026-12-04)

The user soldered a new MOSFET and supplied the slow-test trace. SENSE is LOW
through the initial DISCHARGE/RELEASED stages and HIGH through most CHARGING
readings. This improves the previously permanently low behavior. Replacement
does not prove the old transistor was destroyed: resoldering may also correct
a contact, bridge or connection. The removed device was not independently
tested, and no damaging voltage/current event was measured.

The trace is not completely clean: SENSE becomes LOW for the last two seconds
of CHARGING, then is HIGH for the first two DISCHARGE readings before becoming
LOW. Whether meter contacts, leads or anything else moved was not stated. Do
not declare the charging/discharge path fully validated from this one trace.
Repeat a complete cycle without moving anything and verify VGS and node voltage
if the anomalies persist.

The earlier 1 MHz change selected an internal measurement counter; it did not
drive a 1 MHz waveform onto the MOSFET gate. GPIO voltage levels remained the
same, and each reading still used one charge/discharge sequence. Changing
timing or duty cycle can affect an existing circuit fault, but no evidence
establishes that changing the timer damaged Q1.

For context, 100 nF at 3.3 V stores about 0.54 uJ. Charging through 1 Mohm limits
the steady charge-path current to about 3.3 uA; initial discharge through Q1
bypasses that resistor and can have a higher brief peak. The stated small
reference capacitors at this voltage are not by themselves evidence of a
destructive event. Actual transients, wiring and component condition were not
measured. Possible causes to investigate include device damage, handling/ESD,
soldering issues and intermittent connections, without assigning one as proven.

The checked Vishay 2N7002K datasheet gives VGS absolute maximum +/-20 V and
VDS maximum 60 V; confirm the actual manufacturer's part. These ratings are
not proof that no transient occurred and not full characterization of this
board. No code change, build or electrical intervention was made by the agent.

Reference: [Vishay 2N7002K datasheet](https://www.vishay.com/docs/71333/2n7002k.pdf).

## 31. Resume normal sampling after Q1 replacement (2026-12-04)

The user reports the anomalous transitions in section 30 did not recur in later
slow-test traces, and approved returning to normal sensor readings while keeping
100 ms discharge. `sensor_debug` commit `f117ecd` sets
`CONFIG_MOISTURE_SLOW_GPIO_TEST=n`; the optional test remains available by
setting it to `y` and rebuilding/flashing. Normal sampling uses the restored RTC
timer, ten readings per two-second batch, 100 ms discharge, 10 us release and
10000 us charge timeout. Measurement/filter source and calibration are unchanged.

The user asked whether holding discharge ON for 100 ms damaged Q1. In the shown
circuit/normal sequence, CHARGE is LOW during discharge. The initial capacitor
discharge current falls as the node empties; a HIGH gate does not imply a
continuous large drain current or continuous gate power. A healthy MOSFET may
remain ON when electrical/thermal limits are respected. Duration alone is not
evidence of damage. Faults, transients and replacement/resoldering effects remain
unresolved; the old device was not independently characterized. Do not assign
the failure to the clock or 100 ms hold without supporting measurements.

No build, flash or post-replacement normal-readings capture was run by the agent.
Results remain pending user build/flash. All earlier records are retained and
the network firmware is unchanged by disabling this debug-only test mode.

## 32. Normal sampling resumes with all readings 30 us (2026-12-04)

The user supplied normal `sensor_debug` batches 6..12 (uptime 11376..23373 ms)
after Q1 replacement and disabling the slow test. All 70 raw readings are
30 us, status/filter status 0, ten valid/accepted samples, average 30 us and
displayed moisture 0%. The earlier all-timeout behavior is absent in this trace.
Probe medium, jumper/connection state and actual capacitance are not yet
confirmed for this capture; a follow-up asks whether it is in air, soil or water.

In this restored RTC build, 30 us is one 32768 Hz tick after floor conversion.
It means the detected LOW-to-HIGH transition is fast at the available timing
resolution, not that every analog charge time is precisely 30 us or that
moisture is physically zero. The configured dry endpoint is 30 us, so the
percentage formula necessarily reports 0%. IQR accepts identical values but
does not validate correct probe connection or environmental response.

A dry probe may produce short times; an open probe path can also leave only
stray/input capacitance and charge quickly. Compare unchanged wiring with the
insulated sensing area in air versus water/soil. If the result stays at 30 us
in both conditions, check the probe connection/jumper (JP1 in the supplied
schematic), ground and unintended reference-capacitor selection before declaring
the sensor fixed or adjusting calibration. No source changes, build or agent
serial capture were made for this entry.

## 33. All-30 us trace is an open-circuit baseline (2026-12-04)

The user clarified that no probe was connected during section 32. The 30 us
readings therefore characterize the controller/wiring/input path without the
probe, not a connected dry probe or soil measurement. Stray capacitance, API
overhead and the RTC's 30.5 us quantum can all contribute; this capture does
not establish a precise, invariant 30 us offset.

Do not automatically subtract 30 us from every raw reading. First characterize
the blank and connected probe with sufficient timing resolution if explicit
blank compensation is wanted. A connected dry probe is the appropriate dry
calibration reference, rather than assuming disconnected equals dry.

The existing percentage formula already subtracts its configured dry endpoint:
`100 * (t - dry) / (wet - dry)`, clamped to 0..100. Dry is provisionally 30 us.
Subtracting another 30 only from raw t while keeping these endpoints unchanged
would introduce a second offset and bias the percentage. Applying a constant
offset consistently to t, dry and wet would cancel algebraically before integer
rounding; it does not itself improve the relative calibration. Raw logs remain
unchanged and no firmware/calibration changes were made.

## 34. Connected probe is quieter after replacement; leakage hypothesis (2026-12-04)

The user clarified that reduced noise was observed with the probe connected in
both water and soil, not only in the disconnected 30 us test. This strengthens
the inference that Q1 or connections altered by replacement contributed to the
earlier behavior. No new raw trace/statistical comparison or old-device bench
test was supplied, so the exact failure mechanism remains unconfirmed.

Two distinct discharge-branch effects can affect timing:

- Inconsistent discharge leaves a varying initial capacitor voltage; a higher
  starting voltage reaches the GPIO threshold sooner, shortening charge time.
  A digital LOW check does not establish zero volts.
- Off-state conduction during charging steals current to ground, slowing the
  ramp or preventing HIGH. It may be device leakage, partial turn-on, or a
  parallel path from contamination/soldering/connections. A new part is not
  perfectly leakage-free, but its leakage may be lower/more stable.

The 1 Mohm charging path is particularly sensitive: charging current is
`(3.3 V - Vsense) / 1 Mohm`, initially only 3.3 uA and falling as voltage rises.
Illustratively, at Vsense=2 V it is 1.3 uA; a 0.5 uA unwanted drain current
would divert a substantial fraction. A constant 0.1 uA sink through this model
lowers the eventual voltage by 0.1 V; 1 uA lowers it by 1 V. These are examples,
not measurements of Q1. Near a threshold, a smaller change in current can cause
a much larger timing change. Steady leakage biases results; changing leakage,
gate voltage or electrical pickup can produce variation. A periodic waveform
still needs a periodic influence; leakage alone is not proof of its source.

The Vishay 2N7002K datasheet specifies off-state drain current under stated test
voltage/temperature conditions; its 60 V leakage limit is not a measured value
at this board's 3.3 V. No universal leakage number should be assigned to the old
or replacement component. A multimeter on a 1 Mohm node also adds loading if
used to quantify leakage; account for its input resistance.

Keep the current discharge/filter configuration while collecting connected-
probe comparisons. No code/calibration changes or additional tests were made.
Source: [Vishay 2N7002K datasheet](https://www.vishay.com/docs/71333/2n7002k.pdf).

## 35. Post-replacement soil oscillation persists (2026-12-04)

After reporting quieter connected-probe water/soil tests, the user supplied
consecutive soil batches 232..336, uptime 463379..671379 ms (105 batches over
208 seconds), with restored normal debug settings. The closing next line is
truncated and excluded. Power source, actual temperature/supply waveforms and
grounding are still unspecified; a follow-up asks about PC USB/separate power
and a laptop charger. No fresh agent serial capture was performed.

All shown acquisition/filter statuses are zero, with ten valid readings per
batch; accepted counts span 6..10. Supplied raw values span 457..854 us.
The 105 filtered averages span 542..704 us, mean 616.76 us, a 162 us
peak-to-peak excursion (26.27% of that mean). Displayed percentages span 36..47.
These are relative wetness values from provisional endpoints, not independently
measured soil moisture percentages.

| Batch | Uptime ms | Accepted | Filtered average us |
| --- | --- | --- | --- |
| 232 | 463379 | 10 | 557 |
| 255 | 509380 | 10 | 698 |
| 280 | 559378 | 10 | 542 |
| 296 | 591380 | 10 | 704 |
| 313 | 625379 | 10 | 551 |
| 329 | 657380 | 10 | 698 |
| 336 | 671379 | 10 | 597 |

The drift is present in raw readings: batch 280 has
`579,549,579,549,549,549,549,518,488,518`, and batch 296 has
`671,671,671,701,701,701,762,793,732,640`. Both accept all ten. IQR is not
creating the broad movement, although rejection changes some batch averages.
The two later high groups (296/329) are 66 seconds apart, as are low examples
280/313; the earlier high example 255 is 82 seconds before 296. This supports
quasi-periodic structure, not an established fixed 66-second frequency.
Within-batch features also move in acquisition order. RTC quantization remains
visible but a single 30.5 us quantum does not explain the complete 162 us
average swing.

Q1 replacement restored charging but did not eliminate this soil waveform.
Candidate effects include electrical coupling/ground reference, supply
variation, leakage/threshold changes and interactions with the sampling phase;
none has been measured as the cause. A beat between periodic interference and
sampling could produce a slow apparent cycle, but these logs do not establish
50/60 Hz pickup or justify a mains-specific notch filter.

Next change one test condition at a time: document power/charger connections,
compare power/grounding conditions where practical, and place a stable reference
at the far end of the exact probe leads rather than near the controller. If
using a laptop, unplugging its charger while retaining USB logging is a useful
comparison. Adding battery power while leaving PC USB ground connected does
not isolate that coupling path. A true isolated-power comparison needs isolated
logging or a separate recording arrangement. Keep probe, depth, leads and
current discharge/filter settings fixed during each comparison. Do not mask
this coordinated drift merely by tightening IQR or recalibrating endpoints.

Only documentation changed. General capacitive-sensing references support
checking parasitic coupling and grounding, not a diagnosis of this circuit:
[TI active shielding application report](https://www.ti.com/lit/an/snoa926a/snoa926a.pdf).

## 36. 100 pF reference steady while connected to PC (2026-12-04)

The user supplied batches 78..82 with a stated 100 pF capacitor and confirmed
connection to the PC. All 50 complete raw readings are 213 us, acquisition/
filter statuses zero, all ten accepted, average 213 us and displayed 12%.
The next line is truncated and excluded. These complete batches span about
eight seconds, shorter than the soil trace's approximately minute-scale cycle.

This reference is steady at the RTC's available resolution while PC-connected,
consistent with the earlier longer small-capacitor capture. It does not show
PC USB alone inevitably causing the soil waveform. It does not rule out
coupling involving the soil/probe and USB ground together, or variation below
one RTC quantum. The capacitor's placement at the controller versus far end of
the exact probe leads remains unconfirmed. Its approximately 213 us charging
time is also shorter than the soil trace's roughly 600 us.

Next establish reference location: repeat at the far end of the actual probe
leads with lead placement unchanged, and record at least two to three minutes
to cover several of the observed soil cycles. Compare to the stationary probe
without moving the remaining setup. No source, timing, filtering or calibration
changes were made for this observation.

## 37. Two-minute network reporting and fresh log (2026-12-04)

The user reconnected the probe, requested more readings on `nrf_moisture_node`,
and requested clearing the Pi sensor log. `SAMPLE_INTERVAL_MS` in
`firmware/src/thread_comm.c` changes from 300000 to 120000 ms. The first batch
still follows OPEN; later batches use two-minute start-to-start deadlines.
The existing version 2 Pi collector learns this from OPEN_ACK, so its parser
and code need no interval edit. Its missing-DATA timeout becomes four minutes
after it learns the new two-minute interval. Discharge stays 100 ms; measurement,
filtering, calibration, handshake format and retries are unchanged.

Only the current `/home/abdul/sensor_collector.log` is to be truncated on the
Pi; rotated files and journal history are not deleted. The service can append
new messages afterward. A fresh session after flashing is needed for the
collector to learn the changed interval immediately; restarting the collector
after the flash achieves that without waiting for the old session timeout.
No build or flash is performed by the agent.

## 38. Lower charging resistance and comparator proposal (2026-12-06)

The probe is a separate solder-mask-covered PCB connected by approximately
7 cm wires. The current soil measurements use a mains-powered adapter, not a
laptop. Fixed-capacitor tests were stable, while the probe still shows swings.
The latest downloaded log ends at 2026-12-06 00:40:15; its final session has
169 successful readings, spanning 342..704 us (mean approximately 555 us).
These observations do not establish mains coupling as the cause.

The user proposes lowering the 1 Mohm charging resistor to reduce the sensing
node impedance and susceptibility to external interference. This is a test
hypothesis, not a confirmed fix. Await the user's resistor value and results;
do not change firmware settings during that comparison. Record the resistor,
power source, probe position and resulting raw timings. Lower resistance also
shortens charging time, making the present approximately 30.5 us RTC resolution
more significant. Existing dry/wet endpoints cannot be assumed valid after a
resistor change; displayed percentages are provisional.

The user also proposes COMP/LPCOMP -> PPI -> hardware TIMER capture, retaining
GPIO-controlled NMOS discharge. This could define the voltage threshold and
capture its crossing without GPIO polling latency; it does not eliminate
analog interference. Proposed experiment: COMP with a VDD-relative threshold
(initially VDD/2), a 1 MHz hardware timer, PPI capture on the rising threshold
crossing, and a hardware-synchronized charging edge/timer start. Keep the
100 ms discharge, batch/filter logic and network protocol unchanged. Verify
timer, PPI and GPIOTE resource ownership against Zephyr/OpenThread before use;
include comparator READY handling, stale-event clearing, timeout and cleanup.

Hardware constraint: current SENSE P0.22 is digital-only and cannot be selected
as COMP/LPCOMP's analog input. The sense connection would need an exposed,
unused AIN pin, for example P0.02/AIN0 if available on this particular board.
Charging P0.20 and discharge P0.24 can remain unchanged. No comparator firmware
or wiring changes have been made; obtain approval for the new sense pin and
firmware experiment first. A threshold/timing change requires new calibration
endpoints before moisture percentages can be compared quantitatively.

References: [Nordic COMP](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/comp.html)
and [nRF52840 pin assignments](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/pin.html).


## 39. Comparator capture experiment on sensor_debug (2026-12-06)

Implemented only on `sensor_debug`, with approval. Move SENSE from P0.22 to
P0.02/AIN0; CHARGE remains P0.20 and DISCHARGE remains P0.24. COMP uses a
VDD/2 reference (THUP=THDOWN=31), high-speed mode and no current source.
Its digital input buffer is disconnected. TIMER2 runs at 1 MHz, 32 bits.
A timer compare at 10 us triggers GPIOTE SET through allocated PPI to start
charging; COMP UP captures CC1 and stops TIMER2 through a second allocated PPI
connection/fork. Subtract the 10 us pre-charge interval. This avoids software
polling for either charging-edge timing or threshold capture. The CPU polls
only completion/timeout. Comparator READY and pre-charge LOW checks are bounded;
failed measurements clean up PPI, timer, charging output and comparator.

New backend: firmware/src/moisture_capture.c/h. moisture.c calls it while
retaining ten samples, IQR/average and percentage calculations. prj.conf enables
GPPI; app.overlay prevents Zephyr drivers from claiming TIMER2/COMP/LPCOMP.
GPIOTE uses a channel allocated from the GPIO driver's shared instance, and
PPI connections are allocated rather than hard-coded. Slow GPIO test and startup
messages now identify P0.02. Retain 100 ms discharge, 10 us release, 10000 us
timeout and two-second batches. The old 30/1450 us percentage endpoints and
40 us filter margin remain provisional and need reevaluation; comparator
reference and timing differ from GPIO/RTC measurements. Analog noise can still
cross the comparator threshold. No build, flash or hardware validation run.
The lower-resistance test remains pending user results. The network branch's
uncommitted one-minute interval edit is preserved in a named git stash.

## 40. Charging resistor changed to 300 kohm (2026-12-06)

The user reports replacing the 1 Mohm charging resistor with 300 kohm.
Results are pending. With the same capacitance and threshold, ideal RC
charging time scales to 0.3 times the previous value. The comparator change
also changes the threshold, so this ratio must not be used directly to compare
the old GPIO readings with the new comparator readings. Assess raw average_us
and spread first; the retained 30/1450 us percentage endpoints and 40 us IQR
minimum margin have not been retuned. Both resistor and measurement method
have changed, so any improvement cannot yet be attributed to either alone.
No firmware settings changed for this hardware update.


## 41. Remove slow GPIO test (2026-12-06)

Removed the optional multimeter test source/header, Kconfig option, prj.conf
setting, conditional CMake source and main entry point on sensor_debug. Removed
its README instructions; historical debugging notes remain intact. Normal
COMP/PPI/TIMER sampling and the 100 ms discharge are unchanged. No build run.

## 42. Guard optional comparator current-source API (2026-12-06)

The user build reported an implicit declaration of nrf_comp_isource_set.
The nrfx HAL exposes this API only when NRF_COMP_HAS_ISOURCE is true.
Guard the OFF configuration with that same feature macro so builds without
this optional register skip the absent API. Threshold and timing are unchanged.
No build run by agent.


## 43. Continuous raw stream, 30 ms discharge (2026-12-06)

At user request, shorten each discharge from 100 to 30 ms. The debug main loop
now calls moisture_capture_us directly and prints each elapsed_us immediately,
without ten-sample batching or the two-second deadline. Charging time excludes
discharge and printing. Expected throughput is roughly 30 samples/second,
depending on charging, scheduler and USB output. No filter or percentage is
applied to this stream; existing calculation helpers remain unchanged. Output
is gated by USB DTR; LED toggles every 16 readings. The capture backend now
initializes the charge/discharge outputs itself. SENSE remains P0.02/AIN0,
COMP VDD/2, TIMER2 1 MHz and timeout 10000 us. A below-threshold check does not
prove full discharge: compare against the earlier 100 ms hold for residual
charge effects. No build or flash run by agent.

## 44. Serial logging for later analysis (2026-12-06)

Added scripts/log_serial.py for Windows/Linux. It asserts USB DTR, displays and
saves the full serial output with host receipt timestamps, and parses raw
readings into CSV (received_at, uptime_ms, sample, elapsed_us). Failed -1 values
are retained. Partial lines are buffered, files flushed per reading and closed
on Ctrl+C/disconnection. Each run creates new files under ignored logs/serial/.
Close other serial monitors first. No firmware changes or live capture run.

## 45. Compare 60 ms discharge (2026-12-06)

At user request, increase the discharge hold from 30 to 60 ms to compare raw
reading stability. Update the startup banner and README. Continuous raw output,
COMP VDD/2, TIMER2 1 MHz, timeout and pins are unchanged. Expected throughput
is roughly 16 readings/second. Results pending; no build or flash run by agent.

## 46. Repeated above-threshold result after discharge in soil (2026-12-06)

User reports repeated `Sensor above VDD/2 after discharge` around uptime
119 seconds, samples 1960 onward, approximately 60 ms apart. This happens
before charging/timer capture: charge is commanded LOW, discharge HIGH for
60 ms, COMP START/READY/SAMPLE then RESULT indicates above threshold.
It is not a charging timeout or filter rejection. Actual sensing voltage has
not been measured, so do not attribute it to residual charge or a failed MOSFET
without checking hardware and comparator input/configuration.

While failures repeat, measure relative to common GND: P0.20 should be near
0 V, P0.24 near VDD for almost the entire retry cycle, and P0.02/AIN0 plus
the physical capacitor node should be near 0 V. Verify the sense wire really
moved from P0.22 to P0.02. If the physical node is LOW but COMP reports HIGH,
investigate the sense connection/comparator sampling rather than extending
discharge. If the node is HIGH with the MOSFET gate HIGH, inspect the discharge
path and MOSFET source ground. Brief state transitions may be hidden by a
multimeter. No firmware settings changed for this observation.

## 47. Comparator threshold versus probe capacitance (2026-12-06)

Measuring to VDD/2 does not use only half the probe capacitance: capacitance
affects the entire charging curve. For an ideal RC starting at zero,
t = -R*C*ln(1 - Vthreshold/VDD), so elapsed time is proportional to C at any
fixed threshold. VDD/2 gives 0.693*RC; VDD/8 gives 0.134*RC; 3VDD/4 gives
1.386*RC. Raising the threshold lengthens measurement and increases time
separation between capacitance values, but can increase sensitivity to leakage
or failure to reach the threshold. It also makes the discharge check more
permissive and could hide residual charge. Lowering it makes that check
stricter. Neither change fixes the unexplained above-threshold result after
discharge. Keep VDD/2 pending voltage checks; firmware unchanged.

## 48. Timed soil/dry/water raw test, 10 ms discharge (2026-12-06)

At user request, discharge is now 10 ms. Repeating sequence: SOIL, DRY, WATER,
with a ten-second changeover before each sixty-second recording phase,
including an initial ten-second preparation for SOIL. No samples during
changeovers; countdown prompts identify the next medium. Each raw line includes
medium=SOIL/DRY/WATER; scripts/log_serial.py adds a medium CSV column and still
accepts older unlabelled raw lines. Labels reflect the prompted medium, not
automatic detection. COMP threshold, timer, pins and timeout stay unchanged.
Shorter discharge may reveal residual-charge effects; results pending.
Record windows are checked between measurements and can overrun by one sample.
No build or flash performed by agent.

## 49. Linux UF2 drive automount without desktop login (2026-12-06)

The user currently has to mount the UF2 bootloader drive manually. To mount
it on detection without relying on a graphical desktop session, create a
udev rule invoking systemd-mount. First verify the Linux user's numeric UID
and GID with `id` and verify the bootloader label with `lsblk -f` while the
board is in UF2 mode. The example assumes label NICENANO and UID/GID 1000;
replace these if the actual values differ.

```bash
id
lsblk -f
sudo mkdir -p /mnt/uf2
sudo nano /etc/udev/rules.d/99-nicenano.rules
```

Paste this as one line:

```udev
ACTION=="add", SUBSYSTEM=="block", ENV{ID_FS_LABEL}=="NICENANO", RUN{program}+="/usr/bin/systemd-mount --no-block --automount=no --bind-device --collect --options=sync,uid=1000,gid=1000 $devnode /mnt/uf2"
```

Reload the rules, then reconnect the board in UF2 bootloader mode:

```bash
sudo udevadm control --reload-rules
findmnt /mnt/uf2
ls /mnt/uf2
```

The rule mounts only when the bootloader drive appears; the mount disappears
when flashing reboots/disconnects the board. Use /mnt/uf2 as the UF2 destination
in the Linux flash command instead of the desktop mount location. This single
mount path assumes one matching UF2 board at a time. Avoid a simultaneous
desktop automounter mounting the same drive elsewhere. To undo, remove the
rule file and reload udev rules. Documentation only: no system rule installed
and no build or flash performed by the agent.

Installation follow-up: Linux PC verified UID/GID 1000 and a connected,
unmounted NICENANO vfat device. Noninteractive sudo requires a password, so
agent installation could not proceed. Added the exact rule and installer to
scripts/linux/. Run `bash scripts/linux/install-uf2-automount.sh` from the Linux
checkout and enter the sudo password locally. It installs the rule, reloads
udev and triggers only attached NICENANO block devices. Installation remains
unverified until that command completes.

The user subsequently ran the installer successfully: findmnt confirmed
/mnt/uf2 mounted from /dev/sdb as vfat with sync, uid=1000 and gid=1000.
This remains an optional machine preference, not a standard install step.
The flash command must explicitly use `--mount /mnt/uf2`, not the previous
desktop /media/abdul/NICENANO path. A short optional guide is now in
scripts/linux/README.md, linked from the main README.

## 50. UF2 copy I/O error followed by application USB (2026-12-06)

User reported cp I/O error writing /mnt/uf2/zephyr.uf2. Read-only Linux checks
show a 96768-byte built UF2 and kernel messages at 15:21:35 for the bootloader
USB disconnect, offline writes and FAT errors. At 15:21:36 the board returned
as Zephyr's Moist Node sensor debug USB device, ttyACM0. The bootloader mount
was gone. This is consistent with UF2 accepting the image and rebooting while
Linux still completed writes; it does not prove the exact intended image is
running. Verify its serial banner/behavior. Do not ignore arbitrary copy errors
or declare success from drive disappearance alone. No flash retry, firmware
change or build performed by agent.

## 51. User-reported six-phase results and interpretation (2026-12-06)

Setup: 300 kohm charge resistor, COMP at VDD/2, PPI capture and 1 MHz TIMER2;
current test uses 10 ms discharge. User reports 32573 samples across six
SOIL/DRY/WATER phases. The capture was not found in either checkout's default
log location or common Linux workspace/download locations; its path has been
requested. The statistics below are user-reported, not independently recomputed.

- Soil variation reportedly fell from 11.7% to 1.5..1.9%. This corresponds
  arithmetically to an 83.8..87.2% relative reduction, provided the same metric
  (for example standard deviation / mean) and comparable windows were used.
  Resistor, threshold, timing and discharge changed together, so this does not
  isolate which change caused the improvement.
- Dry readings reportedly stayed at 8 us; water means differed by about 1.6%
  between tests. Repeated 8 us readings demonstrate repeatability at available
  resolution, not sub-microsecond accuracy. Compare equivalent settled windows
  to distinguish water repeatability from immersion drift.
- Reported air-to-water range is approximately 8..187 us, a 179 us span and
  23.4:1 timing ratio. This supports media differentiation under these test
  conditions, not calibrated soil moisture accuracy or linearity.
- A gradual 3..4% rise during water immersion is reported. Dielectric
  relaxation, temperature, coating absorption, wetting/position changes and
  electronics settling are hypotheses; this capture alone cannot identify
  the mechanism. Compare within-phase trends with repeated settled windows.
- Frequency analysis reportedly suggests 50 Hz interference, especially in
  water. This remains unconfirmed. If six phases each cover 60 s, the reported
  count implies about 90.5 samples/s on average (Nyquist about 45.2 Hz).
  A 50 Hz source would alias under uniform sampling at that rate. Use actual
  firmware timestamps within each phase, exclude ten-second changeovers and
  account for nonuniform spacing; do not identify mains from an FFT peak alone.
- TIMER2 quantization is 1 us: one tick is 12.5% of an 8 us reading but only
  about 0.53% of 187 us. This limits low-capacitance detail; timer resolution
  is not total accuracy, which also includes comparator/reference and circuit
  effects. Inspect phase counts, failures, mean, standard deviation, CV and
  early-versus-late means once the raw capture is available.

Separately, the user confirms the UF2 copy with an I/O error actually flashed
the latest application successfully. No firmware changes made for this entry.

## 52. Verified six-phase CSV analysis (2026-12-06)

Source supplied afterward: E:/Startup/iot_moisture_nodes/SW/logs/
sensor-20261206-155705-021624.csv. Read-only analysis confirms 32573 samples,
six contiguous labelled phases and zero negative/failed readings. Phase counts
are 5699, 5729, 5618, 5716, 5732 and 4079. First five phases span about 60 s;
the last water phase is truncated at 43.48 s. Labels are operator prompts,
so medium changes that occur late still contaminate the beginning of a phase.
This verifies and qualifies the user-reported summary in section 51.

For a consistent comparison, use 20..40 s after each phase's first sample;
CV = population standard deviation / mean * 100, with no outlier filtering:

| Phase | Medium | Mean us | CV % | Range us |
| --- | --- | --- | --- | --- |
| 1 | SOIL | 62.323 | 1.183 | 60..64 |
| 2 | DRY | 8.092 | 3.573 | 8..9 |
| 3 | WATER | 183.619 | 1.590 | 176..191 |
| 4 | SOIL | 19.176 | 1.988 | 19..20 |
| 5 | DRY | 8.008 | 1.102 | 8..9 |
| 6 | WATER | 188.426 | 1.548 | 181..196 |

Soil is stable within settled windows but its mean differs by about 69% between
placements; stability is not repeatability. Across 20 s to phase end, soil CVs
are 1.31% and 1.79%. The claimed 84..87% reduction is mathematically correct
against an 11.7% baseline, but that baseline could not be reproduced from these
files with a defined comparable soil window. The unlabelled 30 ms file mixes
media/transitions: its first 20 s has mean 59.10 us and CV about 3.07%.
The 60 ms file is steady around 22 us (CV 1.04%) but has no medium labels.
Do not attribute an improvement to a single setting from these mixed tests.

Dry readings are mostly 8 us with occasional 9 us, not strictly constant.
Water final-five-second means are 187.58 and 190.44 us, a 1.53% difference,
supporting the reported approximately 1.6% endpoint repeatability. Settled
timings thus separate air (~8 us), soil (placement-dependent ~19 or ~62 us)
and water (~188..190 us); this is not calibrated moisture accuracy.

Water rises over time. Relative to its 20..25 s mean, the final-five-second
mean rises 2.86% in phase 3 and 1.95% in phase 6. A universal 3..4% drift is
not established without specifying windows; early samples include transitions.
The physical cause remains unknown.

Within-phase firmware timestamp spacing is 10..11 ms (~93.6..95.5 samples/s).
A detrended sine/cosine least-squares frequency scan from 1 to 60 Hz in 0.1 Hz
steps, using actual nonuniform uptime timestamps in the 20..40 s water windows,
peaks at 50.0 Hz in both tests. Fitted amplitudes are 2.31 and 3.09 us, explaining
about 35% and 67% of detrended variance. This supports a 50 Hz-associated
disturbance, but does not prove a mains coupling path. A uniform-sampling FFT
would risk aliasing; millisecond timestamps, nonuniform sampling and possible
timing-correlated artifacts remain limitations. Confirm with isolated power
or an independently measured electrical waveform before assigning cause.
The 1 us timer quantization is especially significant at 8 us. No firmware,
calibration or filtering changes made; no build or flash performed.

## 53. Future experiment: 16 MHz TIMER2 capture (2026-12-06)

Consider increasing TIMER2 from 1 MHz to 16 MHz (prescaler 4 -> 0) to inspect
short dry-probe measurements with 62.5 ns ticks instead of 1 us ticks. An 8 us
interval would span 128 ticks instead of eight. This improves timing resolution,
not comparator accuracy, analog stability or immunity to the 50 Hz component.

When implementing, scale the charging-start compare and timer-based timeout
to ticks (16 ticks/us), subtract the start offset in ticks, and preserve raw
ticks or fractional microseconds in results/CSV. Returning only integer us
would discard the additional detail. Review conversion, overflow limits and
capture behavior; keep the existing PPI/GPIOTE synchronization, comparator
threshold and discharge unchanged for a controlled comparison. Hardware and
comparator delays still limit total measurement accuracy. Proposal only:
current firmware remains at 1 MHz; no build or flash performed.


## 54. Network comparator batches and fresh Pi capture (2026-12-06)

Ported the tested capture backend to nrf_moisture_node: P0.02/AIN0 SENSE,
P0.20 CHARGE, P0.24 DISCHARGE; COMP VDD/2, TIMER2 1 MHz, PPI/GPIOTE and 10 ms
discharge with 10000 us timeout. The radio driver defaults to TIMER0/1;
TIMER2 is application-owned. GPPI and shared GPIOTE channel allocation avoid
hard-coded channel ownership. No medium sequencing or labels on this branch.
The sensor worker collects ten raw times and queues them unchanged. DATA v2
now carries status plus us=v1,...,v10 instead of average_us/moisture_pct.
Failed samples remain -1; no IQR/average/percentage is applied in this path.
Report interval is 30000 ms, announced to the Pi in OPEN_ACK; first batch
follows OPEN and subsequent deadlines remain sensor-owned/start-to-start.
The saved one-minute edit was restored before replacing it with this requested
30-second interval. Debug branch is unchanged by this network port.

Updated the separate pi_sensor_collector repository to validate/log ten raw
values and acknowledge partial/all-failed batches; averaged packets are no
longer accepted. Twenty collector protocol tests passed, including duplicates,
malformed batches and 150-second missing-DATA recovery. No firmware build or
flash run. Pi deployment and fresh-log verification follow after code sync.
At one batch/30 s, each node sends 2880 batches/day. Collector RAM stores bounded
session metadata, not measurement history; log rotation remains 5 MiB plus
three backups (~20 MiB). Archives are additional disk use. No expected RAM
issue from this reporting rate; successful hardware/network operation still
requires the user's matching firmware build and flash.


Deployment verified: collector main commit 3b1e40c was pushed and pulled on the
Pi; all 20 tests passed there too. sensor-collector.service is active. The old
current log is preserved as /home/abdul/sensor_collector-before-raw-20261206-162431.log
(602228 bytes). /home/abdul/sensor_collector.log was reset and contains the new
collector startup line. The home-directory convenience script was backed up
and updated too. No new sensor DATA can be verified until matching firmware is
flashed. Pi available memory was about 243 MiB at inspection; reporting rate
is not expected to create unbounded memory growth.

## 55. Reduced noise with power-bank supply (2026-12-06)

The user observes that noise appears to decrease after powering the nRF board
from a power bank instead of the DC adapter. This supports investigating
supply noise or coupling through the adapter, but does not establish a mains
coupling path or quantify improvement. Record matched captures with the same
medium, probe position, resistor, firmware and wiring, changing only supply;
also note whether the power bank is disconnected from its charger and whether
USB logging introduces another ground connection. Compare settled-window mean,
CV and the previously observed 50 Hz-associated component. No firmware change.

## 56. Lower noise but gradual charging-time increase (2026-12-06)

The user reports less short-term noise, while charging time still generally
increases gradually. Reduced scatter and slow drift are separate effects;
the power-bank observation does not establish that the longer-term drift is
resolved. This is a qualitative observation pending a defined capture/window
and measured drift rate. Cause remains unconfirmed; compare matched settled
windows with medium, probe position and power conditions recorded. No firmware
or calibration changes made.

## 57. Soil capture powered by Li-ion battery (2026-12-07)

The user confirms that artifacts/soil-data-2026-12-07.log was recorded with
the sensor powered by a Li-ion battery. This records the supply used for that
dataset; charger connection and any additional USB/ground connections were
not specified. No firmware or calibration changes made.

The user reports that the observed noise disappeared after switching to the
Li-ion battery. A gradual increase in charging time remains and requires
analysis of this capture. This is the user's observation; the drift rate and
cause have not yet been quantified or established.

The user's leading hypothesis is moisture absorption by the probe PCB's FR4
or solder mask, causing the gradual charging-time increase. This remains
unconfirmed: the log alone cannot distinguish material absorption from surface
wetting, temperature or electrical drift. A controlled wet/dry/recovery test
with fixed probe position and recorded temperature would help assess this
hypothesis; reversibility and repeatable settling should be checked. No
firmware or calibration changes made.

## 58. Stable water timing and proposed soil polarization test (2026-12-08)

The user observes that charging time in water remains almost constant in the
latest water capture (artifacts/sensor-data-2026-12-08-water.log), unlike the
gradual rise observed in soil. This is a reported trend, not yet quantified
here using matched windows.

User hypothesis: ions in water can redistribute quickly near the insulated
probe surfaces, giving a higher charging time promptly. In soil, redistribution
through connected water-filled pores and changing contact as soil settles may
be slower, potentially causing delayed polarization and a rising measured
charging time. The user proposes shortening excitation to limit this effect.
This mechanism is unconfirmed: the electrodes are insulated, so the proposal
concerns redistribution outside the solder mask, not demonstrated direct ion
contact with copper. Stable water timing alone does not distinguish this
hypothesis from PCB/coating absorption, soil contact or temperature effects.

User clarification (2026-12-27): the proposed charging-frequency mechanism is
progressive ion transfer and accumulation/deposition at the outer solder-mask
surface under repeated charging, potentially increasing effective measured
capacitance and charging time. The solder mask is already a dielectric; the
proposed change would be in its surrounding/interfacial electrical response,
not formation of the dielectric itself. Deposition, reversibility and dependence
on excitation rate remain unconfirmed. The longer sampling-interval experiment
is intended to help distinguish excitation-count effects from elapsed-time drift.

Proposed next hardware experiment: reduce the charging resistor from 300 kohm
to 30..50 kohm, retaining the comparator threshold and other settings for a
controlled comparison. For an ideal RC with unchanged capacitance/threshold,
charging times become about 10..17% of their 300 kohm values. An 8 us dry
reading would become roughly 0.8..1.3 us, making the present 1 us timer output
too coarse for useful dry-probe detail; revisit the planned 16 MHz raw-tick
capture before interpreting low-end differences. A smaller resistor does not
by itself establish reduced ionic effects: probe voltage waveform, excitation
duration/duty cycle and time between samples also need consideration. Record
wet/dry/recovery drift under matched conditions. Resistor change is proposed,
not confirmed installed; no firmware or calibration changes made.


## 59. Apply 16 MHz timer on network branch (2026-12-08)

At user request, nrf_moisture_node TIMER2 prescaler changes 4 -> 0 (16 MHz,
62.5 ns ticks). Scale the 10 us charging-start compare to 160 ticks and the
10000 us timeout to 160000 ticks; subtract the start offset in ticks. Preserve
raw ticks in moisture_samples and transmit ten exact decimal microsecond values
in the existing us= field (tick/16, e.g. 129 ticks = 8.0625 us). Integer-only
helpers remain for compatibility but do not determine transmitted values.
No float printf or whole-us truncation in the send path. Failed samples stay -1.
Threshold VDD/2, pins, 10 ms discharge, ten-sample batches and 30 s reporting
are unchanged; sensor_debug remains at its existing 1 MHz configuration.

The Pi collector validates decimal values on the 1/16 us grid, logs the original
payload unchanged and accepts earlier whole-us raw values too. Tests cover
fractional tick values, range, malformed fractions and failure sentinels. Timer
resolution is not comparator/circuit accuracy; the higher clock alone does not
eliminate analog drift or interference. Existing Pi captures are preserved;
no log reset requested for this change. No firmware build or flash by agent.

Collector deployment verified: commit 851ea8c pushed/pulled on Pi; 22 protocol
tests passed locally and on Pi, and sensor-collector.service restarted active.
All tick-to-decimal conversions from 0..160000 ticks were checked for exactness;
worst intended DATA length is 202 bytes within the 256-byte firmware buffer.
No end-to-end fractional readings verified before the matching sensor flash.


## 60. Twenty-minute sampling interval for drift comparison (2026-12-11)

At user request, nrf_moisture_node SAMPLE_INTERVAL_MS changes from 30000 to
1200000 ms. Compare whether gradual charging-time increase depends on elapsed
time or measurement/excitation count. First batch still follows OPEN; later
batches follow twenty-minute start-to-start deadlines. Ten closely spaced raw
readings per batch, 16 MHz timing, VDD/2 threshold, pins and 10 ms discharge
remain unchanged. Medium sequencing remains debug-only.

The previous fixed 15-minute sensor session timeout would expire before the
next batch, so it now tracks interval + five minutes (25 minutes). Pi maximum
accepted interval increases from ten to twenty minutes; undiscovered-session
retention also covers maximum interval + recovery grace. Its missing-DATA
recovery becomes 22 minutes after the latest new DATA. Tests cover interval
acceptance, the recovery deadline and discovery-gap retention. At this rate
one node produces 72 batches / 720 raw values per day; no unbounded reading
history is stored in RAM. Compare drift per hour and per batch under matched
physical conditions. No firmware build/flash or log reset performed by agent.

Collector cbed0ea deployed successfully to Pi and service restarted active.
All 24 protocol tests passed locally and on Pi. The earlier latest soil-log
download was retried successfully as artifacts/soil-data-2026-12-11.log;
current Pi log was preserved. Sensor still requires user build and flash.

## 61. Replacement RCP initially has no active dataset (2026-12-25)

After replacing the Pro Micro RCP and flashing current radio_rcp firmware,
collector discovery failed. Read-only checks found collector active, but OTBR
Thread disabled, interface down, SRP disabled, no children and dataset active
returning NotFound. Spinel CLI access worked. The replacement radio EUI64 is
f4ce36f84da17277; /var/lib/otbr/thread contains distinct saved-state files for
that identity and the former f4ce36f0fa38fa83. Thus persistent OTBR storage
exists, but the replacement radio did not initially have the prior dataset.

Ran the existing configure_lab_network.py on Pi to restore the matching
MoistNodeDemo dataset and enable Thread/SRP, preserving its previous-state
backup under /var/backups/pi-sensor-network-0eso006d. Verified OTBR leader and
SRP running. No sensor child or service was registered at the final check;
sensor restart/status is needed after network restoration to continue diagnosis.
No firmware changes, build, flash or collector log reset performed.
