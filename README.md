# Moisture sensor debugging — Pro Micro nRF52840

Branch: `sensor_debug`, based on `nrf_moisture_node`. This is a local USB/GPIO
measurement image. OpenThread, UDP, SRP, network keys and Bluetooth are removed
or disabled. No Pi, receiver, radio RCP, network connection or application
handshake is needed.

## What runs

`main.c` configures the onboard LED, then calls `ping_moisture_sensor()` directly
in the main Zephyr thread. It collects ten consecutive raw charge times on
approximately one-second start-to-start deadlines. The first batch starts at
boot. The LED toggles each batch. Sampling continues with the USB terminal
closed; opening the terminal prints a fresh banner and subsequent batches.

The GPIO pins are unchanged:

| Signal | Nordic GPIO |
| --- | --- |
| SENSE input | P0.22 |
| CHARGE output | P0.20 |
| DISCHARGE output | P0.24 |

Each sample uses a 50 ms discharge hold (reduced from the 100 ms trial so ten
measurements fit in the one-second batch period), the unchanged 10 microsecond
release delay and the current 100,000 microsecond charge timeout retained from
the user's reference-capacitor test. TIMER2 is a dedicated
32-bit counter at 1 MHz: one tick is one microsecond. The old 32768 Hz
`k_cycle_get_32()` timing is no longer used for charge measurement. Zephyr's RTC
still schedules sleeps/deadlines; changing its tick rate is not necessary.

`firmware/app.overlay` enables TIMER2 with prescaler 4 (16 MHz / 16), and
`CONFIG_COUNTER=y` enables Zephyr's counter API/driver. The measurement validates
the timer's readiness, frequency and width. It starts/stops the counter around
each charge, including cleanup on failure. GPIO polling still detects the edge;
this is 1 us timer resolution, not a guarantee of 1 us absolute accuracy or
hardware edge capture. Interrupts and GPIO/API overhead can still affect results.

Ten discharge holds consume about 500 ms; ten full 100 ms charge timeouts add
about one second before other overhead, so an all-timeout batch cannot meet the
one-second target. Missed deadlines are skipped. A reference taking about 85 ms
per charge similarly exceeds a one-second total batch window. The configured
interval remains a start-to-start target, not a guarantee of every-second output.
The ten readings are collected together, not spaced one second apart. Failed
readings are excluded, then a sorted copy is filtered using 1.5 x IQR boundaries.
The accepted times are averaged, and only that final average is converted to
one percentage. The original raw values are retained for logging.

Q1 is the median of the lower half and Q3 the median of the upper half; for an
odd valid count, the central reading is excluded from both halves. Boundaries
use `margin = max(1.5 * (Q3 - Q1), 40 us)`. Inclusive boundaries are
`Q1 - margin` through `Q3 + margin`. Adjust `MOISTURE_MIN_MARGIN_US` in
`moisture.h` to tune the minimum margin. With ten valid
readings, Q1 is the third sorted value and Q3 the eighth. Failed readings do not
participate. At least three valid readings are required to filter and at least
three accepted readings to report an average; otherwise average/percentage are
`NA`. Quartiles retain half-microsecond precision; the average truncates to whole
microseconds. The 40 us minimum applies whenever the IQR margin is below 40 us,
including zero IQR. For Q1=Q3=640 us, readings from 600 through 680 us are accepted.
Small batches can still miss outliers; inspect the raw logs when tuning.

### Calculation example and response

For `610,610,640,640,640,640,640,640,671,671`, Q1 and Q3 are both
640 us. IQR is zero, so the 40 us minimum gives inclusive boundaries of
600..680 us. All ten readings survive; the integer average is 640 us. With
dry=30 us and wet=1450 us, the percentage is
`100 * (640 - 30) / (1450 - 30) = 42` after integer truncation.
An isolated 900 us reading would be rejected if those quartiles stay at 640 us.

For the sorted batch `946,946,1037,1037,1129,1190,1281,1342,1525,1892`,
Q1=1037 us, Q3=1342 us and IQR=305 us. The margin is 457.5 us, so the
boundaries are 579.5..1799.5 us. The 1892 us reading is rejected; the nine
remaining values average to 1159 us, which gives 79% with the current endpoints.

Filtering is independent for each batch; previous averages are not reused.
An isolated spike may be rejected, while a sustained change affecting most
samples shifts the quartiles and can appear in the next result. A change during
a batch may be averaged or partly rejected. The one-second schedule sets the
reporting cadence; the filter adds no deliberate delay. It cannot distinguish a
brief real moisture change from electrical interference. The minimum margin
keeps normal small variations when IQR is small; normal 1.5 x IQR filtering
applies whenever its margin is at least 40 us.

Set `MOISTURE_DRY_US` and `MOISTURE_WET_US` in `firmware/src/moisture.h` to the
charging times for a dry sensor in air (0%) and a sensor in water (100%). The
endpoint values are configured in that header. Replace them with measured values
and rebuild before interpreting percentages.

The relative wetness formula is `100 * (reading - dry) / (wet - dry)`, with integer
truncation and clamping to 0..100. The wet endpoint must exceed the dry endpoint.
Failed readings or invalid endpoints (negative dry, or wet <= dry) print `NA`. This is a relative
wetness scale, not a measured soil water-content percentage.

Example USB output (illustrative, using dry=100 us and wet=1,000 us):

```text
Moist Node sensor debug: Zephyr ...
SENSE=P0.22 CHARGE=P0.20 DISCHARGE=P0.24
Charge timer=TIMER2 at 1000000 Hz; discharge=50 ms; release=10 us; timeout=100000 us
10 raw charge times every 1000 ms; -1=failed sample; 1.5x IQR filter
Minimum IQR margin: 40 us
uptime=2210 ms batch=2 status=0 us=550,550,550,550,550,550,550,550,550,2000 valid=10 accepted=9 filter_status=0 average_us=550 moisture_pct=50 LED=heartbeat running
```

`status=0` means all ten measurements succeeded. A negative status indicates
an error; each failed sample is `-1`, while successful samples remain available.
`filter_status=0` means a filtered average is available, even if some individual
measurements failed. `valid` excludes failures; `accepted` counts readings inside
the IQR boundaries (zero if there were too few valid readings to filter).
The existing driver prints details for discharge, pre-charge and timeout failures.
If a batch overruns a deadline, missed deadlines are skipped rather than queued.
A main-loop configuration failure is not saved for replay; reopen/reset with the
monitor connected if the application never reaches its measurement loop.

## Files

| File | Purpose |
| --- | --- |
| `firmware/src/main.c` | LED, USB banner, raw batch output and one-second scheduling. |
| `firmware/app.overlay` | Dedicated 1 MHz TIMER2, leaving RTC scheduling unchanged. |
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

The debug application now uses TIMER2 at 1 MHz, a 50 ms discharge hold, a 100 ms
charge timeout and one-second batch deadlines. GPIO pins, the 10 us release
delay, filtering and provisional endpoints are retained. The changed timer can
change the reported raw readings; compare new logs and recheck calibration
before interpreting percentages. USB/RTOS interrupts can still affect software
timing; this branch is a debugging aid, not a timing calibration.
No builds or hardware tests were run for this change; build and validate on your
sensor board. The Pi/OTBR and other branches are unchanged. Return to the network
application with `git switch nrf_moisture_node` and rebuild it separately.

## Temporary timer and GPIO diagnostics

The first sensor call runs three approximately 1 ms timer tests while CHARGE
and DISCHARGE outputs are initialized LOW. Each round starts, reads, waits,
reads and stops TIMER2. Results are saved and replayed when a terminal is opened;
the test is not rerun on each terminal connection. Expected `ticks_1ms` is near
1000, and the independent RTC check `rtc_us` should also be near 1000 with its
coarser 30.5 us granularity. Interrupts can lengthen the wait; this is a sanity
check, not a precision frequency calibration. API return codes should be 0;
negative values indicate errors, with -125 (`ECANCELED`) marking skipped reads.
Register snapshots should show prescaler=4, mode=0 (timer), bitmode=3 (32-bit)
in all three rounds. Differences after stop/start help identify a state problem.

The first sample of every batch records GPIO snapshots at `discharge`,
`released`, and either `high` or `timeout`. Normal output latches are 0/1 during
discharge, 0/0 after release, and 1/0 at the end of charging. `sense` is the
GPIO input result; negative is a read error. `charge_rc` and `discharge_rc` are
the return codes from the corresponding output commands. A stage may be absent
when the sample returns early.

Output latches are read directly because output pins need not have their input
buffers connected. A correct latch does not prove voltage at the pin, resistor
or capacitor; use a scope for electrical confirmation. Snapshots only read state,
but add a little overhead to that first sample. Diagnostic output is printed
after the batch, not inside the timed charge. Timing text in the banner comes
from `moisture_get_timing()` and the same constants used by the measurement,
so changing the timeout no longer leaves a hardcoded banner behind.
