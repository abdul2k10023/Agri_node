# Moisture sensor debugging — compact reference

Updated 2026-12-27. Summary of [debugging.md](debugging.md); the detailed history
remains the source for captures, test conditions and historical configurations.
Current settings below were checked against `nrf_moisture_node` source.

## Current measurement and reporting

| Item | Setting |
| --- | --- |
| Sensor | Pro Micro nRF52840; separate insulated PCB probe on ~7 cm wires |
| Charging resistor | Last reported installed: 300 kΩ; originally 1 MΩ |
| Pins | SENSE P0.02/AIN0; CHARGE P0.20; DISCHARGE P0.24 |
| Threshold/timing | COMP at VDD/2; TIMER2 16 MHz, 0.0625 µs ticks |
| Sequence | 10 ms NMOS discharge, 10 µs release, charge with 10,000 µs timeout |
| Hardware capture | PPI/GPIOTE starts charging; COMP crossing captures/stops timer |
| Network batch | Ten raw values, no IQR filtering, average, percentage or medium labels |
| Reporting | First batch after OPEN, then every 20 minutes; sensor session timeout 25 minutes |
| Pi recovery | Reported interval + two minutes; currently 22 minutes |

Between measurements, DISCHARGE is LOW (NMOS off) and CHARGE is LOW; the probe
can discharge through the charging resistor but is not actively grounded by
the MOSFET. The 10 ms hold is currently a literal `k_msleep(10)` in
`firmware/src/moisture_capture.c`.

Raw ticks are sent as exact decimal microseconds, e.g. 129 ticks → `8.0625`.
`-1` marks a failed sample. The Pi records all ten values in acquisition order.
The separate `sensor_debug` branch also supports 16 MHz capture and serial CSV;
its test repeats SOIL → DRY → WATER, 60 s recording with 10 s changeovers.

## Confirmed problems and fixes

- **SRP stuck at ToAdd:** the sensor joined Thread and could be pinged, but
  crypto allocation failed while preparing registration. OpenThread free
  buffers did not measure the separate crypto heap. Current fix:
  `CONFIG_MBEDTLS_HEAP_SIZE=16384`; temporary diagnostics were removed.
- **SENSE stuck near ground:** removing the discharge MOSFET released the node;
  replacing it restored charging and reduced noise. This implicates that branch
  or its connections, but does not prove transistor damage or leakage. The
  earlier claim that the schematic reversed source/drain was withdrawn.
- **Old timing quantization:** the RTC gave ~30.5 µs steps; a disconnected probe
  reading of 30 µs was not a measured fixed overhead to subtract. COMP/PPI/timer
  capture replaced GPIO polling. Timer resolution does not equal total accuracy.
- **Optional HAL API build error:** guard `nrf_comp_isource_set()` with
  `NRF_COMP_HAS_ISOURCE`. The slow GPIO multimeter test was subsequently removed.
- **RCP TX timing:** hardware delayed TX selected by `CONFIG_NET_PKT_TXTIME=y`
  caused an undefined `nrf_802154_transmit_raw_at` reference. Keep it disabled;
  use OpenThread software TX timing. Current Zephyr enables software timing
  for Thread ≥1.2; the RCP selects Thread 1.4, so the former explicit override
  is redundant in that configuration.

## Noise, stability and remaining drift

- Fixed capacitors were stable: the 100 nF trial had ~0.11% peak-to-peak variation
  in filtered batch averages; a small reference remained at 213 µs at the old
  RTC resolution. Stability depends on those particular test conditions.
- Soil showed coordinated high/low movement across many samples. IQR filtering
  cannot reliably reject a disturbance shifting most of a batch. Longer
  discharge helped some trials but did not establish a general cure.
- A six-phase CSV contained 32,573 successful readings. Settled soil CVs were
  1.31% and 1.79%, but the two soil means differed substantially (~62 versus
  ~19 µs). Within-window stability does not establish placement repeatability.
  The claimed 84–87% improvement needs a consistently defined baseline.
- Dry readings were mostly 8 µs; water endpoint means differed by ~1.53%.
  These results predate 16 MHz capture. Actual-timestamp analysis found a
  50 Hz-associated component in both water tests; mains coupling was not proven.
- The user reports noise disappeared with Li-ion battery power, while gradual
  charging-time increase persisted in soil. Water timing was later reported
  nearly constant. Quantify drift with matched windows and power conditions.

Leading unconfirmed explanations are FR4/solder-mask moisture absorption,
surface wetting/contact/temperature changes, and slower ionic redistribution
or polarization in soil. Stable water measurements alone do not identify the
mechanism. The 20-minute interval experiment compares drift per elapsed hour
against drift per batch/excitation count; keep other conditions fixed.

Proposed, not confirmed installed: 30–50 kΩ charging resistance and a protective
coating. Changing resistance or coating changes the response and requires new
calibration. Old dry/wet endpoints and display percentages are not validated
soil-water-content measurements. A VDD/2 threshold measures the capacitance
through its charging curve; it does not use only half the probe capacitance.

## Pi/OTBR recovery and logs

- Pi Zero 2 W: `abdul@192.168.178.30`; Docker container `otbr`; Thread `wpan0`,
  discovery uplink `wlan0`; sensor service `_moisture._udp`, UDP 4242.
- Collector repository: `~/pi_sensor_collector`; active log:
  `~/sensor_collector.log`. Protocol v2 uses SRP discovery, OPEN/OPEN_ACK,
  DATA/DATA_ACK and per-node/session/sequence duplicate handling. Log rotation:
  5 MiB plus three backups; measurement history is not accumulated in RAM.
- **Replacement RCP on 2026-12-25:** new EUI64 `f4ce36f84da17277` selected
  different persisted settings from old `f4ce36f0fa38fa83`. Dataset was absent,
  Thread/SRP disabled. Restored the existing lab dataset with the project helper;
  OTBR became leader and SRP ran. A subsequent reboot check retained the new
  radio's dataset; sensor attachment must be checked separately.

```bash
sudo systemctl restart sensor-collector
tail -f ~/sensor_collector.log
sudo docker exec otbr ot-ctl state
sudo docker exec otbr ot-ctl child table
sudo docker exec otbr ot-ctl srp server state
sudo docker exec otbr ot-ctl srp server service
```

If the active dataset is genuinely missing, the existing **lab-network** helper
is `sudo python3 ~/pi_sensor_collector/configure_lab_network.py`. It backs up
the prior state and restores the demonstration network; do not use it to
overwrite a different intended network.

Linux UF2 automount at `/mnt/uf2` is an optional machine preference. Use
`bash radio_rcp/flash.sh --transport uart --mount /mnt/uf2` for the RCP project,
or `bash scripts/linux/flash.sh --mount /mnt/uf2` for the sensor project.
A copy I/O error can accompany bootloader reboot: verify the application USB
device and intended banner rather than assuming success from disappearance.
