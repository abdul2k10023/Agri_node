# Moisture sensor debugging — Pro Micro nRF52840

Branch: `sensor_debug`, based on `nrf_moisture_node`. This is a local USB/GPIO
measurement image. OpenThread, UDP, SRP, network keys and Bluetooth are removed
or disabled. No Pi, receiver, radio RCP, network connection or application
handshake is needed.

## What runs

`main.c` configures the onboard LED, then calls `ping_moisture_sensor()` directly
in the main Zephyr thread. It collects five consecutive raw charge times on
approximately two-second start-to-start deadlines. The first batch starts at
boot. The LED toggles each batch. Sampling continues with the USB terminal
closed; opening the terminal prints a fresh banner and subsequent batches.

The measurement implementation in `moisture.c/.h` is unchanged:

| Signal | Nordic GPIO |
| --- | --- |
| SENSE input | P0.22 |
| CHARGE output | P0.20 |
| DISCHARGE output | P0.24 |

Each sample retains the 20 ms discharge hold, 10 microsecond release delay,
10,000 microsecond charge timeout and existing cycle-counter conversion. The
five readings are collected together, not spaced two seconds apart. No
averaging, calibration or percentage conversion is applied.

Example USB output (values are illustrative):

```text
Moist Node sensor debug: Zephyr ...
SENSE=P0.22 CHARGE=P0.20 DISCHARGE=P0.24
Five consecutive raw charge times every 2000 ms; -1=failed sample
uptime=2102 ms batch=2 status=0 us=51,52,50,51,53 LED=heartbeat running
```

`status=0` means all five measurements succeeded. A negative status indicates
an error; each failed sample is `-1`, while successful samples remain available.
The existing driver prints details for discharge, pre-charge and timeout failures.
If a batch overruns a deadline, missed deadlines are skipped rather than queued.
A main-loop configuration failure is not saved for replay; reopen/reset with the
monitor connected if the application never reaches its measurement loop.

## Files

| File | Purpose |
| --- | --- |
| `firmware/src/main.c` | LED, USB banner, raw batch output and two-second scheduling. |
| `firmware/src/moisture.c/.h` | Existing sensor GPIO/timing implementation and batch API. |
| `firmware/prj.conf` | GPIO and USB console; networking/Bluetooth disabled. |
| `firmware/CMakeLists.txt` | Compiles only main.c and moisture.c. |
| `firmware/west.yml` | Pinned Zephyr v4.4.0 dependencies. |
| `scripts/`, `scripts/linux/` | Windows and Linux setup/build/flash/monitor tools. |

`thread_comm.c/.h` are removed from this branch. Downloaded dependencies remain
under ignored `deps/`; their containing OpenThread source does not mean this
application links or uses OpenThread.

## Windows (run yourself)

From the repository root:

```powershell
git switch sensor_debug
# For an existing workspace previously using the RCP manifest:
.\.venv\Scripts\python.exe -m west config --local manifest.path firmware

# Only needed if tools/dependencies have not been installed:
# On a fresh checkout, skip the west config command above.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1

# Use a fresh build after changing from networking firmware:
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-clean.ps1

# Double-reset the sensor board; replace H: with its actual bootloader drive:
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive H:

# List ports, then open the board's application COM port:
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1 -Port COM7
```

Output: `build/zephyr/zephyr.uf2`. Later incremental builds use `scripts/build.ps1`.
Windows clean-build removes all of `build/`, including other ignored outputs;
dependencies and environments are preserved. Setup creates a west workspace on
fresh checkouts; an existing RCP workspace must select the firmware manifest
before running an installer that verifies it.

## Ubuntu/Linux (run yourself)

```bash
git switch sensor_debug
bash scripts/linux/install.sh
bash scripts/linux/build-clean.sh

# Double-reset the sensor and substitute the actual mounted UF2 volume:
bash scripts/linux/flash.sh --mount "/media/$USER/ACTUAL_UF2_VOLUME"
bash scripts/linux/monitor.sh
bash scripts/linux/monitor.sh --port /dev/ttyACM0
```

Output: `build/linux/moisture/zephyr/zephyr.uf2`. Later incremental builds use
`scripts/linux/build.sh`. The Linux installer selects `firmware/west.yml`, uses
`.venv-linux` and `.tools/linux`, and supports a separate Python 3.12 installation
on Ubuntu 22.04. See [Linux script details](scripts/linux/README.md).

Serial access may require `sudo usermod -aG dialout "$USER"` followed by a new
login. Both monitors assert DTR; exit with Esc or Ctrl+T followed by Q. Close the
monitor before resetting/flashing. Use a USB data cable. The product string is
`Moist Node sensor debug`; the application port may change after flashing.

## Scope and validation

Only the application/main loop, source list, configuration and documentation
changed. The source branch's sensor pin assignments, measurement sequence,
timeouts and raw readings are preserved. USB/RTOS interrupts can still affect
software timing; this branch is a debugging aid, not a timing calibration.
No builds or hardware tests were run for this change; build and validate on your
sensor board. The Pi/OTBR and other branches are unchanged. Return to the network
application with `git switch nrf_moisture_node` and rebuild it separately.
