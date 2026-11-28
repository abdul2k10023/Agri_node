# Pro Micro nRF52840 USB RCP for Raspberry Pi OTBR

This is a standalone Zephyr Radio Co-Processor application. Flash it onto the
Pro Micro connected to the Pi. This branch contains no remote sensor firmware
and no Pi receiver application.

```text
Raspberry Pi OTBR <--- USB CDC ACM / Spinel ---> Pro Micro nRF52840 RCP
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
| `prj.conf` | Selects RCP architecture and USB; disables text output. |
| `app.overlay` | Routes `zephyr,ot-uart` to the board's existing USB CDC ACM port. |
| `src/main.c` | Compile-time checks; Zephyr initializes the actual RCP. |
| `setup.ps1`, `common.ps1`, `build.ps1` | Independent Windows setup and build. |
| `setup.sh`, `common.sh`, `build.sh` | Independent Ubuntu setup and build. |

The implementation uses the pinned Zephyr OpenThread port, based on the upstream
[coprocessor sample](https://docs.zephyrproject.org/latest/samples/net/openthread/coprocessor/README.html).
No downloaded library sources are modified. Unlike that sample's default NCP
mode, this project selects `CONFIG_OPENTHREAD_COPROCESSOR_RCP=y`.

The board target is **`promicro_nrf52840/nrf52840/uf2`**, retaining the board's UF2
application partition. Do not substitute an nRF52840 DK or Nordic dongle image.
USB product name: `Moist Node OpenThread RCP`. The existing board CDC ACM device
is reused; no second USB port is created. Console, printk, shell and logging are
disabled so they cannot corrupt Spinel traffic. No serial banner or heartbeat
LED is implemented. `main()` returns, leaving USB/OpenThread system threads running.

## Windows setup and build (run yourself)

From the repository root in a normal PowerShell:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\setup.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\radio_rcp\build.ps1
```

Setup installs missing host tools through winget, finds/installs Python 3.12,
creates `.venv`, installs west 1.5.0, fetches the dependencies from this project's
manifest, installs Python base requirements and SDK 1.0.1 with the ARM toolchain.
It reuses suitable existing tools and downloads. Setup does not build firmware.
Optional `-FullTooling` installs broader Zephyr Python tooling. Explicit
`-RepairDependency <west-project-name>` discards changes only in the named
downloaded repository; it is not run automatically.

Output: `build/radio_rcp/zephyr/zephyr.uf2`. There is no dependency on a root
`scripts/` folder or a `firmware/` application.

## Ubuntu setup and build (run yourself)

```bash
bash radio_rcp/setup.sh
bash radio_rcp/build.sh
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

Output: `build/linux/radio_rcp/zephyr/zephyr.uf2`. Invoke scripts with Bash;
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

## Flash over USB

Double-reset the radio board into its UF2 bootloader. Verify the destination
contains `INFO_UF2.TXT`, then copy the RCP image. Replace the example drive/path:

```powershell
Get-Content F:\INFO_UF2.TXT
Copy-Item .\build\radio_rcp\zephyr\zephyr.uf2 F:\zephyr.uf2
```

```bash
cat "/media/$USER/UF2_VOLUME/INFO_UF2.TXT"
cp build/linux/radio_rcp/zephyr/zephyr.uf2 "/media/$USER/UF2_VOLUME/zephyr.uf2"
sync
```

On headless Ubuntu, mount the bootloader volume with write permission for your
normal user first. The board should reboot and the volume disappear. Use UF2
copying rather than a full chip erase, preserving the factory bootloader.
A successful copy is not proof that RCP/Spinel communication works.

## Connect to Raspberry Pi OTBR

1. Plug the flashed board into the Pi with a USB data cable.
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

This project does not install OTBR. No firmware build, USB/Spinel integration,
RF or bootloader test has been run for this configuration. Script syntax checks
cannot confirm board compatibility; build and validate on the actual hardware.
