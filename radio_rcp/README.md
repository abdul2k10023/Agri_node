# Pro Micro nRF52840 USB RCP for Raspberry Pi OTBR

This standalone Zephyr application turns a Pro Micro / SuperMini nRF52840 into
an OpenThread Radio Co-Processor (RCP). Flash it only onto the board connected
to the Raspberry Pi, not the remote moisture sensor.

```text
Pi sensor application + OTBR <--- USB CDC ACM / Spinel ---> Pro Micro RCP
                                                               |
                                                        802.15.4 radio
                                                               |
                                                  Pro Micro sensor child
```

OTBR runs the Thread network stack on Linux. The RCP handles radio operations
and exchanges binary Spinel commands/replies with OTBR over USB. It does not
sample moisture, register an SRP service, process OPEN, or print readings. The
separate Pi receiver application still needs to implement discovery and the
sensor's application handshake; OTBR alone does not implement that protocol.

## Source and configuration

This project uses the RCP functionality provided by the pinned Zephyr v4.4.0
OpenThread integration. Its starting point is the upstream
[coprocessor sample](https://docs.zephyrproject.org/latest/samples/net/openthread/coprocessor/README.html),
already present under `deps/zephyr/samples/net/openthread/coprocessor`.
No downloaded Zephyr sources are modified.

| File | Purpose |
| --- | --- |
| `CMakeLists.txt` | Independent Zephyr application compiling only `src/main.c`. |
| `prj.conf` | Select RCP, USB CDC ACM, packet buffers and disable console/logging. |
| `app.overlay` | Route `zephyr,ot-uart` to the board's existing `board_cdc_acm_uart`. |
| `src/main.c` | Compile-time guards; system initialization runs the actual RCP. |
| `build.ps1`, `build.sh` | Separate Windows/Linux RCP build wrappers. |

Board target: **`promicro_nrf52840/nrf52840/uf2`**. It uses the board's existing
UF2 application partition and USB device definition; do not substitute a DK or
Nordic USB-dongle image. The configured USB product name is
`Moist Node OpenThread RCP`.

Unlike the default upstream sample's NCP configuration, this application selects
`CONFIG_OPENTHREAD_COPROCESSOR_RCP=y`. Coprocessor mode selects manual Thread
startup: the host controls it rather than the radio autonomously forming a
sensor network. There are no network credentials in this application; provision
the complete Thread dataset on OTBR and the sensor separately.

There is one USB CDC ACM port. Console, printk, logging and shell are disabled
so they cannot inject text into Spinel. `main()` returns without starting a
sensor task; Zephyr's USB/OpenThread threads continue running. No heartbeat LED
or readable serial banner is implemented.

## Build on Windows (run yourself)

The normal Windows setup installs the shared toolchain and dependencies:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1
```

Output: `build/radio_rcp/zephyr/zephyr.uf2`. The sensor source directory is not
used by this build. The existing `scripts/build.ps1` still builds the sensor.
The Windows RCP wrapper shares the existing workspace operation lock.

## Build on Ubuntu (run yourself)

If you previously completed the Ubuntu setup on `sensor_node`, its ignored
`.venv-linux`, dependencies and SDK remain available after switching branches.
They can be reused without copying or recreating the virtual environment.

```bash
bash radio_rcp/build.sh
```

Output: `build/linux/radio_rcp/zephyr/zephyr.uf2`. Linux and Windows use separate
virtual environments, SDK directories and CMake caches. Do not run Windows and
Linux workspace operations concurrently; their locks are independent.

For a fresh Linux checkout, install the host dependencies from the upstream
[Linux setup guide](https://docs.zephyrproject.org/latest/develop/getting_started/installation_linux.html)
first. Python 3.12+ and its venv support are required. On Ubuntu 22.04, install
Python 3.12 alongside the system Python as described in the Ubuntu guide on
`sensor_node`; do not replace the system `python3`. Then, from the repository
root (use a newer supported interpreter if 3.12 is not your installed version):

```bash
python3.12 -m venv .venv-linux
.venv-linux/bin/python -m pip install 'west==1.5.0' 'cmake>=3.28,<5' 'ninja>=1.10'
export PATH="$PWD/.venv-linux/bin:$PATH"

# Only for a fresh checkout without .west:
.venv-linux/bin/python -m west init -l firmware
.venv-linux/bin/python -m west update --narrow --fetch-opt=--depth=1
.venv-linux/bin/python -m pip install -r deps/zephyr/scripts/requirements-base.txt
export ZEPHYR_BASE="$PWD/deps/zephyr"
.venv-linux/bin/python -m west sdk install --version 1.0.1 \
  --install-dir "$PWD/.tools/linux/zephyr-sdk-1.0.1" --gnu-toolchains arm-zephyr-eabi
bash radio_rcp/build.sh
```

The `firmware/west.yml` manifest remains the common dependency source even
though the application source for this build is `radio_rcp/`. Do not run
`west init` again in an existing workspace. Setup and SDK installation download
dependencies; the final build command compiles the RCP.

## Flash the RCP

Double-reset the USB radio board into its UF2 bootloader. Check the destination
volume contains `INFO_UF2.TXT`. Copy the **RCP** image to that volume:

Windows example (replace `F:` with the actual bootloader drive):

```powershell
Get-Content F:\INFO_UF2.TXT
Copy-Item .\build\radio_rcp\zephyr\zephyr.uf2 F:\zephyr.uf2
```

Ubuntu example (replace the volume name/path):

```bash
cat "/media/$USER/UF2_VOLUME/INFO_UF2.TXT"
cp build/linux/radio_rcp/zephyr/zephyr.uf2 "/media/$USER/UF2_VOLUME/zephyr.uf2"
sync
```

The board should reboot and the UF2 drive disappear. The root project's
`scripts/flash.ps1` selects a sensor image, so do not use it to flash this RCP.
Use UF2 copying rather than a chip erase, preserving the factory bootloader.

## Connect to Raspberry Pi OTBR

1. Plug the flashed board into the Pi with a USB data cable.
2. Find its application serial port, for example `/dev/ttyACM0`:

   ```bash
   ls -l /dev/serial/by-id/
   ```

3. Configure OTBR's radio URL to open that port using Spinel over HDLC:

   ```text
   spinel+hdlc+uart:///dev/ttyACM0
   ```

   Prefer the actual `/dev/serial/by-id/...` path when available. Do not use the
   temporary UF2 bootloader port or open a serial monitor on the Spinel port.
   There are no TX/RX GPIO wires when using native USB CDC ACM.

4. For native OTBR, put the radio URL in `/etc/default/otbr-agent` alongside the
   Thread interface `-I wpan0` and your actual uplink, for example `-B eth0`.
   Preserve the other options needed by your OTBR installation. Restart it and
   inspect its logs:

   ```bash
   sudo systemctl restart otbr-agent
   sudo journalctl -u otbr-agent -n 100 --no-pager
   sudo ot-ctl version
   sudo ot-ctl state
   ```

   With Docker, set `OT_RCP_DEVICE` to that URL and pass the serial device into
   the container. Follow the current official
   [native](https://openthread.io/guides/border-router/build-native) or
   [Docker](https://openthread.io/guides/border-router/build-docker) guide for the
   rest of the Pi setup and required device/service permissions.

5. Verify that OTBR initializes the RCP without Spinel timeouts or incompatible
   RCP API/version errors. A serial device appearing alone is not proof that
   Spinel communication works. The radio firmware and OTBR host build must have
   compatible RCP/Spinel versions; do not assume every OTBR release matches.
   `disabled` can be normal before creating/starting the Thread network.
6. Provision a complete matching operational dataset on OTBR and the remote
   sensor, start the network, then verify that the sensor attaches as a child.
   Enable OTBR SRP/advertising support and the separate Pi application for
   `_moisture._udp` discovery and OPEN/DATA/ACK handling.

This project does not install/configure OTBR or implement the Pi receiver.
No build, USB/RCP integration, RF or bootloader test has been run for this
Pro Micro configuration. Compile with your normal workflow and validate it on
the actual boards before treating it as a working radio image.
