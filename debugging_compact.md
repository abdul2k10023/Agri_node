# Compact debugging timeline

Condensed issue -> troubleshooting -> outcome sequence from [debugging.md](debugging.md).
Settings below describe each trial at that point. Full traces remain in the original.

## 1. UART communication failed - November 29

Checked crossed TX/RX and common ground. Corrected wiring; Spinel replies
confirmed Pi-to-RCP communication.

## 2. OTBR rejected the RCP; TX-timing fix broke linking - November 29

Enabled Thread 1.4 and transmit security. Hardware delayed TX then failed with
`nrf_802154_transmit_raw_at` undefined. Disabled NET_PKT_TXTIME and used software
TX timing; OTBR accepted the radio. Later inspection confirmed Zephyr already
enables software timing for this Thread version, making the explicit override
redundant in that configuration.

## 3. Collector could not discover the production sensor - November 29

Compared protocols: collector expected multicast DISCOVER; sensor used SRP and
waited for OPEN. Added DNS-SD discovery and unicast sessions. Subsequently
standardized on protocol v2.

## 4. Sensor joined but SRP stayed ToAdd - November 29-December 1

Verified child attachment, IPv6 ping and SRP server selection. Temporary
tracing found insufficient crypto memory despite free OpenThread buffers.
An 8 KiB heap trial restored registration; recurrence in shared firmware was
resolved with a 16 KiB mbedTLS heap. Removed temporary diagnostics.

## 5. Soil readings oscillated; IQR missed the swings - December 2

Compared raw batches, filtered averages and water results. Tried 100 ms
discharge: some traces improved, but soil oscillation returned. A disturbance
shifting most samples together could pass IQR; longer discharge was not a proven cure.

## 6. Check probe versus measurement electronics - December 4

Substituted fixed capacitors. A 100 nF trial showed ~0.11% peak-to-peak variation
in filtered means; a small reference stayed at 213 us at old RTC resolution.
These reference tests were stable under their recorded conditions.

## 7. Probe and test capacitors stopped reaching HIGH - December 4

Extended timeout, tried other capacitors, introduced a 1 MHz timer diagnostic,
then rolled timing/firmware back. Failures persisted after rollback, pointing
toward hardware. The timer change did not establish the cause.

## 8. Locate the stuck-low sensing node - December 4

Added slow GPIO states for a multimeter. Charging resistor input was ~3.3 V;
output/SENSE stayed near ground even with probe removed. Removing the discharge
MOSFET released SENSE. An initial schematic pin-reversal claim was withdrawn.

## 9. Replace the discharge MOSFET - December 4

Replacement restored charging/discharging and reduced noise. This implicated
the discharge branch or connections, without proving transistor damage/leakage.
No evidence established timer frequency as the cause of damage. Soil
oscillation still remained.

## 10. Explain the disconnected-probe 30 us result - December 4

Confirmed the probe was absent. The old RTC tick was ~30.5 us; treated this as
a resolution-limited baseline, not a measured fixed overhead to subtract.

## 11. Replace GPIO threshold polling - December 6

Moved SENSE P0.22 -> P0.02/AIN0. Added COMP VDD/2, PPI/GPIOTE and 1 MHz TIMER2
capture, initially retaining 100 ms discharge. Changed 1 Mohm charging resistance
to 300 kohm. Multiple changes prevented attributing improvement to one alone.
Removed the temporary slow GPIO test.

## 12. Comparator build failed on optional API - December 6

Guarded unavailable `nrf_comp_isource_set` with NRF_COMP_HAS_ISOURCE.
Threshold and timing settings were unchanged.

## 13. Batch logging hid individual readings - December 6

Enabled immediate raw output and 30 ms discharge; added serial log/CSV capture.
Raised discharge to 60 ms for comparison. Repeated `above VDD/2 after discharge`
errors occurred before charging. Requested SENSE/gate voltage checks rather
than assuming more discharge time would fix them.

## 14. Separate medium changes from measurements - December 6

Selected 10 ms discharge. Added repeating SOIL -> DRY -> WATER phases: 60 s
recording, 10 s changeover, with labelled serial/CSV values. No samples during
changeovers. This sequencing remained debug-only.

## 15. Linux UF2 mounting/flashing problems - December 6

Added optional NICENANO automount at /mnt/uf2; user confirmed mounting.
Corrected flash destination from the old /media path. A copy I/O error coincided
with reboot into the application; USB/serial checks and the user confirmed
flashing succeeded. Automount remained an optional PC preference.

## 16. Verify claimed stability gains - December 6

Analysed 32,573 readings across six phases: no failures; final water phase
truncated. Settled soil CVs were 1.31%/1.79%, but means differed ~62 versus
~19 us, so placement repeatability was not established. Water endpoint means
differed ~1.53%. Actual-timestamp analysis found a 50 Hz-associated component;
the coupling path remained unconfirmed. The claimed 84-87% improvement still
needed a consistently defined baseline.

## 17. Test the supply and port raw reporting - December 6-7

Power-bank operation reportedly reduced noise; Li-ion battery operation later
reportedly removed it. Gradual soil drift remained. Recorded battery-powered
soil data. Ported comparator capture to nrf_moisture_node, sending ten raw
values every 30 s; updated Pi parsing. No medium labels, average or percentage
in the network path; failed samples stayed -1.

## 18. Water stays steadier than soil - December 8

Recorded nearly constant water timing versus gradual soil drift. Proposed FR4/
solder-mask absorption and slower soil ionic redistribution as hypotheses,
not confirmed mechanisms. The user's specific hypothesis is that more frequent
charging drives ion migration and progressive accumulation at the outer solder-mask
surface. This might change interfacial polarization and increase effective measured
capacitance over time, causing longer charging times. The solder mask already acts
as a dielectric between copper and the surrounding medium; ion accumulation does
not create that dielectric. Actual deposition, its reversibility and dependence on
charging frequency have not been established. The later 20-minute interval trial
was intended to test excitation-rate dependence. Proposed coating and 30-50 kohm
tests were not recorded as completed; controlled wet/dry/recovery tests remain needed.

## 19. Short readings needed finer timing - December 8

Raised TIMER2 to 16 MHz on network and debug branches. Scaled start/timeout
counts and preserved ticks as exact decimal microseconds (0.0625 us steps).
Updated Pi parsing and serial CSV; tests passed. Higher timer resolution did
not itself resolve analog drift.

## 20. Compare drift with fewer excitations - December 11-12

Changed reporting 30 s -> 20 min. Extended sensor session expiry to 25 min and
Pi interval acceptance to 20 min; existing interval-plus-two-minute recovery
became 22 min. Tests passed and Pi updated. A later mixed log retained old
30-second packets; latest packet spacing confirmed 20-minute reports. The
requested `30min` filename was only a label.

## 21. Replacement RCP prevented discovery - December 25-26

Collector ran, but Thread/SRP were disabled and active dataset absent.
Checked radio identities and host settings files: replacement radio selected
separate saved state. Restored the existing lab dataset with the project
helper; OTBR became leader and SRP ran. A subsequent reboot retained the new
radio's settings; missing sensor attachment required separate rejoin checks.

## Unresolved follow-up

Quantify battery-powered soil drift per hour and per excitation count under
matched probe placement, temperature, medium and power conditions. The physical
cause remains unconfirmed; absolute moisture calibration is not validated.
