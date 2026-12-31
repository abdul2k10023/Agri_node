# Moist Node firmware for the Pro Micro nRF52840

This Zephyr application measures a probe's charge time and reports ten raw
samples per batch to a Raspberry Pi collector over Thread. A button on the
node lets the operator save dry and wet calibration references.

The board target is `promicro_nrf52840/nrf52840/uf2`. Flashing assumes an
existing UF2 bootloader. Building only requires the host tools.

## Build on Linux

Run from the checkout root. Install the project tools once, then use the
incremental build for everyday edits.

```bash
bash scripts/linux/install.sh
bash scripts/linux/build.sh
```

The image is written to `build/linux/moisture/zephyr/zephyr.uf2`.

## Build on Windows

Run these commands from PowerShell in the checkout root.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

The image is written to `build/zephyr/zephyr.uf2`.

## Flash, operate, and develop

- [Development guide](docs/development.md) — flash and monitor the board, use the calibration button, repair an interrupted install, and check a sensor on the bench.
- [Firmware block diagram](docs/system-diagram.md) and [architecture](docs/architecture.md) — follow a measurement from the probe to a pending packet.
- [Protocol](docs/protocol.md) — check discovery, packets, timing, retries, and collector compatibility.
- [Product intent](docs/prd.md) and [requirements](docs/requirements.md) — distinguish current behavior from operator decisions.
- [Agent guide](AGENTS.md) — start a change in this checkout.
