# Pro Micro nRF52840 OpenThread USB RCP

This branch contains only the radio firmware project for a Pro Micro / SuperMini
nRF52840 attached to Raspberry Pi OTBR. It includes independent Windows and
Ubuntu setup/build scripts and a pinned Zephyr dependency manifest.

The application lives in [`radio_rcp/`](radio_rcp/README.md). It provides binary
Spinel communication over USB CDC ACM, with console/logging disabled. It does
not contain a moisture sensor application, sender/receiver implementation, or
Pi application. OTBR runs separately on the Pi.

## Windows

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\setup.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1
```

Output: `build/radio_rcp/zephyr/zephyr.uf2`.

## Ubuntu

```bash
bash radio_rcp/setup.sh
bash radio_rcp/build.sh
```

Output: `build/linux/radio_rcp/zephyr/zephyr.uf2`.
Ubuntu 22.04 setup installs Python 3.12 alongside system Python when needed;
24.04 provides it by default. Linux setup uses `.venv-linux` and `.tools/linux`.

Double-reset the radio into its UF2 bootloader, check the destination volume
contains `INFO_UF2.TXT`, and copy the appropriate RCP UF2 onto it. See the
[detailed guide](radio_rcp/README.md) for flashing and the Pi OTBR radio URL.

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
