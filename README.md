# Pro Micro nRF52840 OpenThread USB/UART RCP

This branch contains only the radio firmware project for a Pro Micro / SuperMini
nRF52840 attached to Raspberry Pi OTBR. It includes independent Windows and
Ubuntu setup/build scripts and a pinned Zephyr dependency manifest.

The application lives in [`radio_rcp/`](radio_rcp/README.md). It provides binary
Spinel communication over USB CDC ACM or 115200-baud hardware UART, with console/logging disabled. It does
not contain remote moisture-sensor firmware or the nRF sender/receiver experiment.
OTBR runs separately on the Pi. Sensor data collection is maintained in the
standalone [pi_sensor_collector repository](https://github.com/abdul2k10023/pi_sensor_collector);
no collector application is included in this RCP branch.

## Windows

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\setup.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1 -Transport USB
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1 -Transport UART
```

Outputs: `build/radio_rcp/{usb,uart}/zephyr/zephyr.uf2`.

## Ubuntu

```bash
bash radio_rcp/setup.sh
bash radio_rcp/build.sh --transport usb
bash radio_rcp/build.sh --transport uart
```

Outputs: `build/linux/radio_rcp/{usb,uart}/zephyr/zephyr.uf2`.
Ubuntu 22.04 setup installs Python 3.12 alongside system Python when needed;
24.04 provides it by default. Linux setup uses `.venv-linux` and `.tools/linux`.

Double-reset the radio into its UF2 bootloader, check the destination volume
contains `INFO_UF2.TXT`, and flash the selected transport:

```powershell
.\radio_rcp\flash.ps1 -Transport UART -Drive F:
```

```bash
bash radio_rcp/flash.sh --transport uart --mount "/media/$USER/UF2_VOLUME"
```

Replace the drive/mount path and select USB instead of UART as appropriate. See the
[detailed guide](radio_rcp/README.md) for flashing and the Pi OTBR radio URL.

UART uses Pro Micro TX=P0.09 and RX=P0.10, with no RTS/CTS. On Pi Zero 2 W,
connect GPIO14 TX to P0.10 RX, GPIO15 RX to P0.09 TX, and common GND.
The [detailed guide](radio_rcp/README.md#connect-uart-to-raspberry-pi-zero-2-w)
covers Pi UART enablement, Bluetooth/console changes and the OTBR URL. USB
remains the default build transport; UART firmware still supports UF2 flashing
through the factory USB bootloader.

For a prebuilt Docker-based OTBR installation on the Pi, use
`radio_rcp/pi-install-otbr.sh` on the Pi with sudo after configuring/rebooting
UART. It configures the radio and uplink but does not create a Thread dataset.
See the [OTBR installation guide](radio_rcp/README.md#install-prebuilt-otbr-on-the-pi).

The project is based on Zephyr v4.4.0 and SDK 1.0.1. No builds or hardware tests
have been run for this board configuration. Script syntax checks do not prove
that the firmware compiles or communicates with OTBR.

Sensor applications remain on the separate `nrf_moisture_node` and `sensor_node`
branches. On this branch, setup selects `radio_rcp/west.yml`; after switching
back to a sensor branch, restore its manifest before using west:

```text
west config --local manifest.path firmware
```

Use west from that branch's Python environment. The `.west` metadata and ignored
download/build directories are local workspace state, not branch-specific Git
files. Existing ignored sensor build artifacts are not deleted by this cleanup.
