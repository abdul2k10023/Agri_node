# Firmware development and board checks

## Setup and build

**Current.** Start with the [install and build commands](../README.md). Run scripts from the checkout root. The [west manifest](../firmware/west.yml) pins upstream Zephyr v4.4.0. The installers select west 1.5.0 and Zephyr SDK 1.0.1. West drives CMake and Ninja. Application sources are under `firmware/`. West owns the Git checkouts under `deps/`.

| Workflow | Linux (Ubuntu) | Windows (PowerShell) |
|---|---|---|
| Host setup | Installer selects Python 3.12+ and sets up `.venv-linux`. Use `--skip-host-tools` if host dependencies are already managed. Optional `--full-tooling` adds broader Zephyr tooling. | Installer selects Python 3.12, uses winget for missing host tools, and creates `.venv`. Optional `-FullTooling` installs broader tooling. Use the README's process-local script policy invocation. |
| Clean rebuild | `bash scripts/linux/build-clean.sh` | `powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-clean.ps1` |
| Build diagnostics | The build script reports flash usage from the binary, static RAM from the linker map, and UF2 file size. | The build script checks for the expected UF2. A clean rebuild removes the Windows build directory, `build/`, which also contains Linux output in a shared checkout. |

The installers need network access and disk space for downloaded tools and sources. Rerun the same installer after an interruption. Run one install/build/clean at a time on the same host checkout. If a Windows dependency checkout is incomplete, stop other Git operations first. For example, to repair the downloaded `cmsis-dsp` checkout:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1 -RepairDependency cmsis-dsp
```

**Repair discards local changes in the named downloaded dependency.** Substitute the west project named by the failure. For past hardware or SRP failures, start with the [compact debugging timeline](../debugging_compact.md) and follow up in the [full log](../debugging.md).

## Flash and monitor

**Current operator procedure.** Connect the moisture board over USB and double-reset into its UF2 bootloader. Identify its mounted volume by `INFO_UF2.TXT`. Substitute the actual mount or drive and the enumerated application serial port below. A host configured to mount this board at `/mnt/uf2` can use that path.

```bash
bash scripts/linux/flash.sh --mount "/media/$USER/ACTUAL_UF2_VOLUME"
bash scripts/linux/monitor.sh
bash scripts/linux/monitor.sh --port /dev/ttyACM0
```

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive F:
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1 -Port COM7
```

After flashing, the board reboots and the bootloader volume disappears. A monitor invocation without a port lists available ports. Opening the application port asserts DTR and prints a fresh banner. Press Esc to exit and close the monitor before reflashing.

## Capture dry and wet references

**Current.** Wire a normally open switch between P1.11 and GND. Each successful gesture updates persistent calibration.

- **Dry in air:** Tap twice. Each press and the gap between taps must be at most 350 ms. Two 150 ms flashes confirm success.
- **Wet in fully watered soil:** Hold for five seconds and release to re-arm. Five 80 ms flashes confirm success.
- **Failure:** Three fast flashes indicate failure. Check the console references, in 0.0001 µs units. An unset reference is −1. A wet reference must exceed dry when both exist. The next OPEN announces a valid pair.

## High-priority unit tests to add

**Proposed.** These cases describe future firmware tests. Use deterministic inputs, a fake clock and transport, and an in-memory settings backend so they can run without a board.

| Case | Stimulus | Expected observations |
|---|---|---|
| Encode a raw batch | Supply ten acquisition-order tick values including 129, a failure, and 160,000. Repeat with ten successful captures. | The corresponding DATA entries are exactly `8.0625`, `-1`, and `10000.0000`. Preserve all ten positions. Status is negative for the partial failure and zero for the successful batch. |
| Persist and announce calibration | Supply valid ticks 16 and 32 plus eight failures for dry. Save, capture a higher wet reference, simulate a reboot, and issue OPEN. Separately try all-failed capture, reversed limits, and a settings write error. | Dry is 15,000 in 0.0001 µs units. A dry-only OPEN omits the pair. After reload, OPEN_ACK includes both saved values. Each failed update leaves the previous valid pair available. |
| Retry and acknowledge a batch | Repeat the same OPEN. Inject wrong-peer and wrong-sequence ACKs. Advance the clock through three send deadlines and the final wait. In a separate run inject a matching ACK after the first retry. | Duplicate OPEN preserves schedule and session. With missed ACKs the node sends identical bytes at 0, 5, and 10 seconds relative to the first send. After the last wait it drops the pending batch and can sample at the next deadline. A matching ACK cancels remaining retries. |

## Short bench smoke checklist

1. Open the console and check the board banner, reference values, and heartbeat. Reading the references preserves the existing calibration.
2. On the intended lab network, check the child role and SRP service registration separately. Verify that the collector discovers the expected node and accepts its OPEN_ACK.
3. Match the first DATA session and sequence on the collector to the node's transmission. Verify ten values and successful acknowledgement. For a timing check, observe the next batch around the 20-minute deadline.

The Windows procedure was checked against its scripts. The smoke checklist is for operator execution on hardware.
