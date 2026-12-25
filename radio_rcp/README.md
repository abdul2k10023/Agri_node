# Pro Micro nRF52840 USB/UART RCP for Raspberry Pi OTBR

This is a standalone Zephyr Radio Co-Processor application. Flash it onto the
Pro Micro connected to the Pi. The RCP project contains no remote sensor firmware
or receiver application. The separate [Pi collector](https://github.com/abdul2k10023/pi_sensor_collector)
provides the host application without adding sensor code to the RCP build.

```text
Raspberry Pi OTBR <--- USB or UART / Spinel ---> Pro Micro nRF52840 RCP
                                                        |
                                                 802.15.4 network
```

OTBR runs the Thread network stack on Linux. The RCP performs radio operations
requested through binary Spinel commands. The Pi application and remote Thread
devices are separate projects; application discovery and OPEN/DATA/ACK messages
are not implemented by this radio firmware.

## Files

| File | Purpose |
| --- | --- |
| `west.yml` | Pins Zephyr v4.4.0 and its dependency manifest. |
| `CMakeLists.txt` | Builds only the RCP application's `src/main.c`. |
| `prj.conf` | Shared RCP configuration; disables text output. |
| `usb.conf`, `uart.conf` | Transport settings selected at build time; UART has no RTS/CTS. |
| `uart.overlay` | Route Spinel to UART0, 115200 baud, TX=P0.09 and RX=P0.10; disable runtime USB. |
| `app.overlay` | Routes `zephyr,ot-uart` to the board's existing USB CDC ACM port. |
| `src/main.c` | Compile-time checks; Zephyr initializes the actual RCP. |
| `setup.ps1`, `common.ps1`, `build.ps1` | Independent Windows setup and build. |
| `setup.sh`, `common.sh`, `build.sh` | Independent Ubuntu setup and build. |
| `flash.ps1`, `flash.sh` | Copy the selected transport's UF2 to its bootloader volume. |

The implementation uses the pinned Zephyr OpenThread port, based on the upstream
[coprocessor sample](https://docs.zephyrproject.org/latest/samples/net/openthread/coprocessor/README.html).
No downloaded library sources are modified. Unlike that sample's default NCP
mode, this project selects `CONFIG_OPENTHREAD_COPROCESSOR_RCP=y`.

The RCP explicitly selects Thread 1.4 and Nordic radio encryption
(`CONFIG_NRF_802154_ENCRYPTION=y`). Thread 1.4 enables OpenThread's software
transmit-timing fallback. Hardware packet transmit timing is disabled
(`CONFIG_NET_PKT_TXTIME=n`): the pinned Nordic open-source service layer disables
its delayed-TX API, so enabling that path causes an undefined reference to
`nrf_802154_transmit_raw_at` at link time. The software fallback is intended to
supply `tx-timing`, while radio encryption supplies `tx-security`, as required
by the installed OTBR host. The earlier default Thread 1.1 image replied to
Spinel queries but OTBR rejected it with `RadioSpinelIncompatible`. Rebuild and
reflash, then verify the actual reported capabilities and OTBR initialization;
software timing accuracy also needs hardware validation. This configures
radio-level Thread security, not application encryption.

The board target is **`promicro_nrf52840/nrf52840/uf2`**, retaining the board's UF2
application partition. Do not substitute an nRF52840 DK or Nordic dongle image.
USB is the default transport. Its product name is `Moist Node OpenThread RCP`. The existing board CDC ACM device
is reused; no second USB port is created. Console, printk, shell and logging are
disabled so they cannot corrupt Spinel traffic. No serial banner or heartbeat
LED is implemented. `main()` returns, leaving transport/OpenThread system threads running.

## Windows setup and build (run yourself)

From the repository root in a normal PowerShell:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\setup.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1 -Transport USB
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1 -Transport UART
```

Setup installs missing host tools through winget, finds/installs Python 3.12,
creates `.venv`, installs west 1.5.0, fetches the dependencies from this project's
manifest, installs Python base requirements and SDK 1.0.1 with the ARM toolchain.
It reuses suitable existing tools and downloads. Setup does not build firmware.
Optional `-FullTooling` installs broader Zephyr Python tooling. Explicit
`-RepairDependency <west-project-name>` discards changes only in the named
downloaded repository; it is not run automatically.

Outputs: `build/radio_rcp/usb/zephyr/zephyr.uf2` and `build/radio_rcp/uart/zephyr/zephyr.uf2`. There is no dependency on a root
`scripts/` folder or a `firmware/` application.

## Ubuntu setup and build (run yourself)

```bash
bash radio_rcp/setup.sh
bash radio_rcp/build.sh --transport usb
bash radio_rcp/build.sh --transport uart
```

Use your normal user, not root. Setup uses sudo for apt packages and repository
configuration. On Ubuntu 22.04, it installs Python 3.12, venv support and headers
alongside system Python using the third-party
[deadsnakes PPA](https://launchpad.net/~deadsnakes/+archive/ubuntu/ppa) when no
supported interpreter exists. It leaves the system `python3` unchanged. Ubuntu
24.04 already supplies Python 3.12. Python 3.12+ is required; newer Ubuntu/Python
combinations have not been tested.

Setup creates `.venv-linux`, installs west 1.5.0 plus CMake/Ninja inside it,
fetches Zephyr v4.4.0 and dependencies, and installs SDK 1.0.1 under `.tools/linux`
(or reuses a registered SDK). The ARM toolchain is `arm-zephyr-eabi`. x86_64 and
ARM64 hosts use the same target; ARM64 skips x86-only multilib packages.

Optional setup flags:

```bash
bash radio_rcp/setup.sh --full-tooling
bash radio_rcp/setup.sh --skip-host-tools
```

`--skip-host-tools` skips apt and Python installation, so suitable packages and
an interpreter with venv support must already exist. Existing incomplete or
outdated virtual environments are not deleted automatically. No Python or
pySerial source files are patched.

Outputs: `build/linux/radio_rcp/usb/zephyr/zephyr.uf2` and `build/linux/radio_rcp/uart/zephyr/zephyr.uf2`. Invoke scripts with Bash;
executable permissions are not required. Linux and Windows use separate
virtual environments, SDK directories and CMake caches. Their locks are
independent, so do not run workspace operations concurrently across operating
systems in one checkout.

## Workspace manifest and branch switching

Both setup scripts initialize a fresh workspace using `west init -l radio_rcp`.
For an existing workspace in this repository, they select
`west config --local manifest.path radio_rcp`. They do not recreate `.west` or
reset dependency repositories. Build wrappers require this manifest selection;
run setup even when reusing tools from another branch.

`radio_rcp/west.yml` is self-contained and keeps the existing `deps` layout.
No dependency on `firmware/west.yml` remains. When returning to a sensor branch,
its setup/build expects `manifest.path=firmware`; restore that with west from
the appropriate Python environment. Ignored environments and downloaded sources
remain reusable, but CMake caches must remain separated.

## How transport selection works

Both build wrappers default to USB and use separate directories for each
transport. They pass `-DRCP_TRANSPORT=usb` or `-DRCP_TRANSPORT=uart` at initial
configuration. CMake selects `prj.conf` plus the corresponding `.conf` and
selects `app.overlay` (USB) or `uart.overlay` (UART) before Zephyr processes them.
The same RCP `src/main.c` and OpenThread implementation are compiled in both.
Compile-time guards require a supported, enabled transport and no console output.
The hardware UART profile is guarded as 115200 baud without flow control.

For direct west builds, select a separate build directory and pass
`-- -DRCP_TRANSPORT=uart` after the application arguments. Old images directly
under `build/radio_rcp/zephyr` or `build/linux/radio_rcp/zephyr` are not selected
by the new wrappers. Use the transport subdirectories listed above.

## Flash over USB

Double-reset the radio board into its UF2 bootloader. Verify the destination
contains `INFO_UF2.TXT`, then run the flash wrapper. Both the transport and
destination are mandatory. These examples flash UART; select USB instead when
using USB Spinel. Replace the example drive/mount path with the actual one:

```powershell
.\radio_rcp\flash.ps1 -Transport UART -Drive F:
```

```bash
bash radio_rcp/flash.sh --transport uart --mount "/media/$USER/UF2_VOLUME"
```

On headless Ubuntu, mount the bootloader volume with write permission for your
normal user first. The scripts check that the image and bootloader marker exist
before copying, and do not build, format, mount or erase disks. Windows uses
`build/radio_rcp/<transport>/zephyr/zephyr.uf2`; Linux uses
`build/linux/radio_rcp/<transport>/zephyr/zephyr.uf2`. Manual UF2 copying also
works. The board should reboot and the volume disappear. Use UF2
copying rather than a full chip erase, preserving the factory bootloader.
A successful copy is not proof that RCP/Spinel communication works.

## Connect to Raspberry Pi OTBR over USB

1. Build and flash the USB profile, then plug the board into the Pi with a USB data cable.
2. Find its application serial device:

   ```bash
   ls -l /dev/serial/by-id/
   ```

3. Set OTBR's radio URL to the corresponding device, for example:

   ```text
   spinel+hdlc+uart:///dev/ttyACM0
   ```

   Prefer its stable `/dev/serial/by-id/...` path when available. No TX/RX GPIO
   wires are needed. Do not open a serial terminal on this binary Spinel port.
4. For native OTBR, configure `/etc/default/otbr-agent` with this URL, the Thread
   interface (`-I wpan0`), and the actual uplink (`-B eth0` or `-B wlan0`). Preserve
   other installation-specific arguments. Restart and inspect it:

   ```bash
   sudo systemctl restart otbr-agent
   sudo journalctl -u otbr-agent -n 100 --no-pager
   sudo ot-ctl version
   sudo ot-ctl state
   ```

   With Docker, set `OT_RCP_DEVICE` to the URL and pass that serial device into
   the container. Follow the official
   [native](https://openthread.io/guides/border-router/build-native) or
   [Docker](https://openthread.io/guides/border-router/build-docker) setup guide.
   Ensure the service/container has serial-device permissions. For non-root
   serial users, Ubuntu normally uses the `dialout` group (log in again after
   adding group membership).
5. Verify that OTBR initializes the RCP without Spinel timeouts or incompatible
   API/version errors. Serial enumeration alone is insufficient. RCP and host
   versions must be compatible; not every OTBR release is guaranteed to match.
   A `disabled` state can be normal before provisioning and starting a network.
6. Provision the network dataset on OTBR and participating Thread devices.
   Network credentials belong to the host/device commissioning flow, not this
   RCP image. SRP/discovery and application handshake support belong in OTBR and
   separate endpoint applications.

## Connect UART to Raspberry Pi Zero 2 W

Build/flash the UART profile. It reuses the Pro Micro board's default UART0
pinctrl: TX=P0.09 and RX=P0.10, 115200 baud, 8 data bits, no parity, one stop
bit (8N1), and no RTS/CTS. Confirm those Nordic pin numbers against your board's
silkscreen/pinout; physical header positions and Arduino labels are different.
The board definition already configures the NFC-capable pins as GPIO.

With both boards powered off while wiring:

| Raspberry Pi Zero 2 W | Pro Micro nRF52840 |
| --- | --- |
| GPIO14 / physical pin 8 (TX) | P0.10 (RX) |
| GPIO15 / physical pin 10 (RX) | P0.09 (TX) |
| GND, for example physical pin 6 | GND |

Use 3.3 V logic, not RS-232 or 5 V signal levels. Power the Pro Micro through a
suitable board supply or USB; TX/RX wires do not supply power. The UART firmware
has no runtime USB serial device, although the factory UF2 bootloader still
appears over USB after a double reset. It can still be flashed over USB.

On Raspberry Pi OS, configure the GPIO serial port for OTBR:

The reproducible helper `radio_rcp/pi-configure-uart.sh` applies the UART boot
settings below on a Pi Zero 2 W. Run it on the Pi using sudo, not on your build
computer. It backs up the boot files and prior service states under
`/var/backups/moist-node-uart.*`, disables Bluetooth/serial-login services,
and does not reboot or install OTBR. Reboot separately when ready. Manual steps:

1. Run `sudo raspi-config`, choose Interface Options -> Serial Port, disable
   the serial login shell and enable the serial hardware. This removes the
   login console from the transport so it cannot inject text into Spinel.
2. To use the PL011 UART on the header, put these settings under the applicable
   section (for example `[all]`) in `/boot/firmware/config.txt`; older systems
   use `/boot/config.txt`:

   ```ini
   enable_uart=1
   dtoverlay=disable-bt
   ```

   Remove conflicting Bluetooth/UART remapping settings rather than stacking
   incompatible overlays. This disables Bluetooth, but not Wi-Fi. If Bluetooth
   is required, an alternative mapping needs separate configuration.
3. Disable its Bluetooth UART service, then reboot:

   ```bash
   sudo systemctl disable hciuart
   sudo reboot
   ```

4. Confirm the serial alias and that no login console is using it:

   ```bash
   readlink -f /dev/serial0
   cat /proc/cmdline
   ```

   On this mapping the alias should select the PL011, normally `ttyAMA0`.
   Ensure no `console=serial0,...`, console for the actual UART, or early UART
   debug output remains in the boot command line. Do not open a serial monitor
   on the port while OTBR uses it. Ubuntu on a Pi may use different boot/service
   configuration; these raspi-config steps are specifically for Raspberry Pi OS.
5. Replace the USB radio URL in native OTBR's `/etc/default/otbr-agent` with:

   ```text
   spinel+hdlc+uart:///dev/serial0?uart-baudrate=115200
   ```

   Do not add `uart-flow-control`: this profile has no RTS/CTS wires and disables
   hardware flow control. In OpenThread's host parser, the presence of that
   parameter enables flow control; `uart-flow-control=0` is not a safe substitute
   for omitting it. With Docker, change `OT_RCP_DEVICE` and the passed-through
   device to the GPIO UART, following the resolved device path as needed.
   Preserve the Thread/uplink options (`-I wpan0`, `-B wlan0` for Wi-Fi).
6. Ensure the OTBR service/container can access the UART, restart OTBR, and
   inspect `journalctl -u otbr-agent` for successful RCP initialization.

RTS/CTS can pause transmission when a receiver is busy, reducing buffer overflow.
It is not configured in this initial three-wire profile. Adding it later means
assigning two extra pins on both boards, crossing RTS to CTS, and enabling it in
both devicetrees and OTBR. Start with short wires and verify Spinel stability;
heavy traffic or higher baud rates may warrant hardware flow control.

See the official [Pi UART configuration guide](https://www.raspberrypi.com/documentation/computers/configuration.html#configure-device-tree-overlays-for-uarts)
for PL011/Bluetooth routing and the
[Spinel framing specification](https://github.com/openthread/spinel-spec/blob/master/core/appendix-framing.md)
for transport/flow-control details.

## Install prebuilt OTBR on the Pi

After applying the UART configuration and rebooting, copy
`radio_rcp/pi-install-otbr.sh` to the Pi and run it with sudo. This is a Pi host
installer, not a firmware build script. It installs Debian's Docker package and
the official `openthread/border-router` ARM64 image without compiling sources.

It configures Wi-Fi uplink `wlan0`, UART `/dev/ttyAMA0` at 115200 baud without
flow control, IP forwarding and IPv6 router-advertisement acceptance. Host
settings are saved in `/etc/sysctl.d/60-moist-node-otbr.conf`, OTBR settings in
`/etc/otbr/docker.env`, and persistent OTBR data in `/var/lib/otbr`. The selected
image digest is saved in `/etc/otbr/image` and used to pin the created container.
Existing relevant configuration and forwarding values are backed up under
`/var/backups/moist-node-otbr.*`. An existing container named `otbr` is never
overwritten. The image is pulled when absent; updating it later is explicit.

```bash
sudo bash pi-install-otbr.sh
sudo docker logs --tail 100 otbr
sudo docker exec otbr ot-ctl version
sudo docker exec otbr ot-ctl state
```

The installed service is a Docker container, not a native `otbr-agent.service`.
Use `sudo docker stop otbr` / `sudo docker start otbr` to manage it. It is set to
restart after reboot unless explicitly stopped, and container logs are capped
at two 5 MB files for SD-card space. Docker starts on boot. No user is added to
the Docker group; use sudo for administration.

The installer starts OTBR to test the radio but does not create a Thread dataset
or reboot. If no correctly flashed/powered/wired RCP responds, stop the container
to avoid repeated retries and restart it after the radio is ready. Installing
OTBR is separate from validating Spinel and provisioning the Thread network.
No Pi application receiver is installed by this script.

The RCP build does not install OTBR; the separate Pi helper above does. No firmware build, verified USB/Spinel integration,
RF or bootloader test has been run for this configuration. Script syntax checks
cannot confirm board compatibility; build and validate on the actual hardware.
