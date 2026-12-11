# Moist Node - Pro Micro nRF52840

Zephyr starter firmware for a Pro Micro / SuperMini nRF52840 clone with an
existing UF2 bootloader. It blinks the onboard LED, prints status over USB, and
joins an OpenThread network as an always-awake child. A Raspberry Pi application
discovers the sensor and opens a session to receive ten raw charging times
every 20 minutes. No medium labels, averaging or percentage is sent. The Pi needs OTBR and separate RCP radio firmware. BLE is not enabled.

## How the tools fit together

Each tool handles a stage in the same build pipeline:

| Tool | Role |
| --- | --- |
| west | Downloads the pinned Zephyr dependencies and starts the build. |
| CMake | Reads the application, board and configuration; generates build instructions. |
| Ninja | Runs those instructions, rebuilding only what changed. |
| Zephyr SDK | Supplies the ARM compiler and linker that produce the firmware. |

The scripts call west, which calls CMake and Ninja for you. This project uses
**upstream Zephyr**, not Nordic's nRF Connect SDK or the older nRF5 SDK.

Pinned versions: Zephyr **v4.4.0**, west **1.5.0**, Zephyr SDK **1.0.1**,
Python **3.12**. Board: `promicro_nrf52840/nrf52840/uf2`.

## Build, flash, and monitor on Linux

Run these commands from the Agri_node checkout on the `nrf_moisture_node` branch.
Install the project tools once, then build:

```bash
bash scripts/linux/install.sh
bash scripts/linux/build.sh
```

The build produces `build/linux/moisture/zephyr/zephyr.uf2`. Double-reset the
moisture board to open its UF2 bootloader, then replace the example mount path
with the actual mounted volume:

```bash
bash scripts/linux/flash.sh --mount "/media/$USER/ACTUAL_UF2_VOLUME"
```

After the board reboots, list the serial ports and open the one for the board:

```bash
bash scripts/linux/monitor.sh
bash scripts/linux/monitor.sh --port /dev/ttyACM0
```

Replace `/dev/ttyACM0` with the listed device if it differs. Press Esc to exit.
See [Linux script options](scripts/linux/README.md) for clean builds and setup
options.

## Install once after cloning

Open a normal Windows PowerShell in the cloned project folder and run:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1
```

This single command:

- Installs missing host tools through winget: Git, Python 3.12, CMake, Ninja,
  gperf, dtc and 7-Zip. Windows may ask you to approve an installer.
- Refreshes this process's PATH, including winget tools and 7-Zip.
- Creates an isolated Python environment and fetches pinned source dependencies.
- Installs the Python build tools and the ARM toolchain.

You need Windows App Installer (winget), internet access to GitHub/PyPI, and
several GB of free space. Existing suitable tools are reused; rerunning install
is supported. There is no need to activate Python manually or change your
permanent PowerShell policy. The command above bypasses script policy only for
that child process.

Only build-related Python packages are installed by default. The optional
`-FullTooling` flag adds Zephyr's broader test/compliance/vendor tooling.
`setup.ps1` remains a compatibility alias for the unified installer.

## Everyday commands

Run these from the project folder:

```powershell
# Incremental build: use this normally.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1

# Delete the old build and rebuild from scratch.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-clean.ps1

# Delete build outputs without rebuilding.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\clean.ps1
```

Output: **`build/zephyr/zephyr.uf2`**.
Cleaning removes only `build/`; downloaded tools and dependencies are kept.
Use clean-build when changing board/configuration or investigating stale build
results. Ordinary source edits only need the incremental build.

The scripts prevent install/build/clean from overlapping in the same workspace.
A crash releases the operation lock automatically; the presence of the
`.workspace.lock` file itself does not mean an operation is still running.

## Flash over USB

1. Connect the board with a USB data cable.
2. Briefly connect RST to GND twice quickly to enter its UF2 bootloader.
3. Find the new drive containing `INFO_UF2.TXT`.
4. Replace `F:` below with that drive letter:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive F:
```

The helper copies the application UF2 to the drive. The board should reboot,
the drive should disappear, and the LED should blink. The existing bootloader
is preserved. Alternatively, drag `build/zephyr/zephyr.uf2` onto the drive.

## Read USB serial output

List COM ports, then connect using the board's application COM port:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\monitor.ps1 -Port COM7
```

Exit the monitor with **Esc**. Alternatively, press **Ctrl+T**, release, then **Q**.
This is a launch option in our PowerShell wrapper; installed pySerial files are unchanged.
Close the monitor before resetting/reflashing.
The monitor asserts DTR; opening it prints a fresh banner. The LED runs even
when no terminal is connected.

## Where to edit

| Location | Contents |
| --- | --- |
| `firmware/src/main.c` | Application code. |
| `firmware/prj.conf` | Enabled Zephyr features. |
| `firmware/CMakeLists.txt` | Application source list. |
| `firmware/west.yml` | Pinned Zephyr dependency manifest. |
| `deps/`, `.venv/`, `.tools/` | Downloaded sources, Python environment and SDK; ignored by Git. |
| `build/` | Generated firmware and `compile_commands.json` for editors. |

Each dependency is its own Git repository. VS Code workspace settings exclude
these folders from Git scanning. Run **Developer: Reload Window** if old entries
remain; keep the dependency `.git` directories because west needs them.

## If installation is interrupted

First rerun the same install command; completed downloads are reused. Run one
install at a time. For socket/access-denied errors, use a terminal allowed to
access the internet and installed tools. The script cannot grant itself those
permissions.

If Git reports a stale lock or an incomplete dependency checkout, stop other
Git operations and explicitly repair the named dependency, for example:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install.ps1 -RepairDependency cmsis-dsp
```

**Repair discards local changes in that named downloaded dependency.** It
does not reset application files. Use the west project name printed in the
failure (for example, cmsis-dsp). Do not use repair to preserve dependency edits.

If winget is unavailable, install Microsoft App Installer or manually install
the host tools listed above. CMake must be 3.28+, Ninja 1.10+, and dtc 1.4.6+.
Python 3.9 can remain installed alongside the project's Python 3.12.

## Sensor child and Raspberry Pi communication

The sensor firmware is an always-awake Minimal Thread Device (MTD). It requires
an existing parent router, such as OTBR. It cannot form a network alone or act
as a parent for another sensor. The Pi uses a separate nRF52840 radio running
RCP firmware. It exchanges Spinel messages with OTBR over UART.

Application code:

| File | Purpose |
| --- | --- |
| `firmware/src/thread_comm.c/.h` | SRP registration, UDP session, sensor worker, acknowledgements and retries. |
| `firmware/src/moisture.c/.h` | Ten raw measurements, IQR filter, average and percentage conversion. |
| `firmware/src/main.c` | LED/USB loop and regular communication polling. |
| `firmware/prj.conf` | Always-awake child, SRP client, SLAAC and lab network settings. |

### Network provisioning and discovery

The node still uses the preconfigured lab network and RAM-only Thread settings
in `prj.conf`. OTBR must use the same complete active operational dataset,
including network key, channel, PAN IDs and mesh-local prefix. Matching only the
network name is insufficient. Dataset provisioning/commissioning and persistent
storage are not implemented in this change. Before testing, provision or align
the actual active datasets on both sides; do not form an unrelated OTBR network.

Once attached, the node automatically locates an SRP server and registers:

- Host/instance: `moist-<16 hexadecimal node ID>`.
- Service: `_moisture._udp`, UDP port `4242`.
- TXT: `version=2` (sensor-owned reporting interval).
- Addresses: automatically selected by OpenThread, including an OMR address
  when OTBR advertises a suitable prefix.

OTBR needs its SRP server and advertising proxy enabled. The Pi receiver browses
`_moisture._udp.local.` through DNS-SD/mDNS and resolves the advertised IPv6
address and port. Thread attachment alone does not confirm SRP registration.
This repository does not yet include the Pi discovery/receiver application or
RCP project. Discovery and the application session are separate from Thread
network attachment.

In this Pi setup, OTBR publishes the SRP registration via mDNS on `wlan0`.
The collector browses that link for the service and sends application UDP
packets through the Thread interface `wpan0`. The advertisement carries the
sensor's address and port. The readings travel in the `DATA` packets.

```mermaid
sequenceDiagram
    participant S as Moisture sensor
    participant B as OTBR on the Pi
    participant C as Pi collector
    S->>B: Attach to the Thread network
    S->>B: Register _moisture._udp via SRP (port 4242)
    B-->>C: Publish DNS-SD via mDNS on wlan0 (IPv6 address and port)
    Note over S,C: Unicast IPv6 UDP via wpan0 and the Thread radio
    C->>S: OPEN version 2 (request ID)
    S-->>C: OPEN_ACK version 2 (session ID and sensor's interval)
    loop First batch after OPEN, then every 20 minutes
        S->>C: DATA version 2 (sequence, status, average time, percentage)
        C-->>S: DATA_ACK (session ID and sequence)
    end
```

### Application protocol, version 2

All packets are ASCII UDP datagrams without a terminating NUL or newline.
Fields must be in the exact order shown, with one space between fields.
Session, request and sequence fields are unsigned 32-bit integers. `status`,
the ten comma-separated `us` values use exact 0.0625 us increments (-1 marks failure). The sensor owns the reporting
interval through `SAMPLE_INTERVAL_MS` in `firmware/src/thread_comm.c`, currently
1200000 ms (20 minutes). OPEN carries no interval; OPEN_ACK announces the
sensor's interval. To select a different interval, change this sensor constant
and rebuild/flash. A compatible collector learns the interval for each
sensor without a matching hardcoded setting. DATA also uses version 2.

The Pi binds one UDP socket and retains that same source address/port:

```text
Pi -> sensor: OPEN version=2 request=42
sensor -> Pi: OPEN_ACK version=2 request=42 session=123 interval_ms=1200000 node=0123456789abcdef
sensor -> Pi: DATA version=2 node=0123456789abcdef session=123 seq=1 status=0 us=62,63,61,62,63,62,61,62,63,62
Pi -> sensor: DATA_ACK session=123 seq=1
```

The session ID is generated by the sensor. `status=0` means acquisition and
processing succeeded. Negative status reports an acquisition/filter/conversion
error; usable average/percentage values can still accompany partial acquisition
failures. An unavailable average is `-1`, with percentage `-1`. Invalid endpoints
can leave a valid average and percentage `-1`. Only the average and its percentage
are transmitted; individual raw readings and sample counts are not included.
No periodic data is sent until the Pi opens a session. Data is unicast to the
address and port that sent OPEN; there is no multicast telemetry.

**Collector compatibility:** the separately maintained Pi collector at `0c12a6c`
supports this version 2 handshake and is deployed to the Pi service. It accepts
only version 2 advertisements/control packets. Its behavior is:

1. Accept SRP TXT `version=2` when resolving this firmware's service.
2. Send `OPEN version=2 request=NUMBER`, without `interval_ms`.
3. Parse `OPEN_ACK version=2`, capture its `interval_ms`, validate a supported
   positive interval (for example 1000..1200000 ms), and store it per sensor
   session after validating the peer, node, request and session ID.
4. Replace the fixed eleven-minute missing-DATA timeout with the announced
   interval plus 120000 ms (two minutes). Five-minute reporting then gets a
   seven-minute timeout; 20-minute reporting gets a 22-minute timeout. Measure the
   deadline from the last accepted DATA, with OPEN_ACK as the initial baseline;
   repeated ACKs must not keep extending a deadline when DATA is missing.
5. On timeout, retry the same OPEN every five seconds until acknowledged. A
   rebooted sensor creates a new session and sends its first fresh batch after
   OPEN; an identical OPEN in an existing session does not reset its schedule.

Keep DATA version 2 validation, duplicate handling, DATA_ACK, logs and systemd
startup. The matching collector accepts exactly ten raw `us` values in 0..10000 with 0.0625 us resolution
or -1 for a failed measurement. Status zero requires all ten values valid.
This prototype keeps version 2 but changes DATA from averages to raw values;
update the collector together with the firmware. Older advertisements
and control packets are ignored; backward compatibility is not implemented.
The experimental `sensor_node` branch still uses version 1 control and is not
supported by this collector.

After future collector code updates, restart `sensor-collector.service` to load
them. Flash the matching version 2 sensor firmware before expecting discovery.

### Raw measurements

SENSE moves from P0.22 to **P0.02/AIN0**. CHARGE stays P0.20 and DISCHARGE
stays P0.24. Each sample holds the discharge MOSFET on for 10 ms, releases it
for 10 us, and measures charging to COMP's VDD/2 threshold using TIMER2 at
16 MHz. PPI/GPIOTE starts charging at a defined timer compare and captures/stops
the timer at the threshold crossing. Timeout is 10000 us. The 16 MHz timer preserves raw ticks; network values
are formatted as exact decimal microseconds, e.g. 8.0625, without floating-point
printf. Old integer-microsecond helper values are not used for transmission. The same capture
backend is used on sensor_debug; medium prompts and timed medium phases are
exclusive to debug and are not ported here. The tested charging resistor is
300 kohm. Calibration endpoints from the older circuit do not apply.

Every request collects ten readings in acquisition order. The worker queues
those readings without filtering, averaging or conversion to percentage.
A failed reading is -1; other samples are still attempted and transmitted,
with a negative batch status. Old filter/percentage helpers remain available
but are not used in the network acquisition/send path.

At 20-minute reporting, one node sends 72 packets / 720 raw values per day.
The collector retains bounded per-node session state, not measurement history.
Its log rotates at 5 MiB with three backups (about 20 MiB maximum for that file
set); manually archived captures are additional disk usage. Faster reporting
increases traffic and log writes, not an unbounded in-memory readings list.

Receiver requirements:

1. Retry OPEN with the same request ID if OPEN_ACK is lost. An identical OPEN
   from the same endpoint resends OPEN_ACK without resetting the sample schedule.
2. After OPEN_ACK, accept only that sensor/session and acknowledge each DATA.
3. Deduplicate by node/session/sequence. Acknowledge duplicate DATA too, without
   recording it as a new measurement.
4. To start a fresh session from the same endpoint, use a different request ID.
   Another endpoint receives `ERROR busy` until the current session expires.
5. If the sensor reboots or stops responding, rediscover and repeat OPEN.

Session IDs correlate messages; they are not credentials. There is no
application authentication/encryption in this prototype. Thread's standard
network security and SRP's normal registration mechanisms remain enabled.
Authenticated application transport and production commissioning are future work.

### Timing and recovery

A dedicated Zephyr thread waits for measurement requests. The first batch is
requested immediately after a valid OPEN. Subsequent batches are scheduled at
20-minute uptime deadlines, with about one-second polling granularity. Each
batch contains ten consecutive measurements, using a 10 ms
discharge and 10 microsecond release delay for each sample. No extra 20-minute
wait is inserted between the ten samples. Filtering and conversion run in the
sensor worker before results are queued for communication.

The sensor worker sleeps between requests. Communication polling, USB and
OpenThread continue while the worker measures. Sensor measurement never runs
under the OpenThread mutex. The radio remains awake; this is not a low-power
sleepy-device implementation.

Each DATA has at most three send attempts, five seconds apart, including local
send failures. Retries resend the exact same payload/sequence without another
measurement. After the final acknowledgement wait, an unacknowledged batch is
dropped; the next scheduled batch is still attempted. A valid OPEN or matching
pending DATA_ACK refreshes a 15-minute session timeout. Expiry or Thread detach
clears the session, requiring OPEN again. In-flight results from an old session
are discarded. Readings and sessions are not retained across reboot.

The USB status displays ATTACHING, AVAILABLE or SESSION_ACTIVE. AVAILABLE means
a Thread parent is attached, not that discovery registration has completed.
Sampling and communication do not depend on an open USB terminal.

### SRP crypto heap

`prj.conf` reserves a 16 KiB mbedTLS heap for SRP's ECDSA operations, increased
from the previous generated 1 KiB default after registration callbacks reported
`Failed`. The user confirmed that increasing this heap restored operation.
This crypto heap is separate from OpenThread's message-buffer pool; free message
buffers do not establish that cryptographic operations have sufficient memory.
Temporary detailed SRP diagnostics have been removed; the normal ten-second
Thread status still reports the role, session state and SRP service state.

See [debugging.md](debugging.md) for the earlier PSA insufficient-memory evidence,
the Linux 8 KiB trial, the current 16 KiB setting, and historical versus current
protocol verification.

No build or radio/Pi integration test has been performed for this change. Build
using the existing user-run workflow, then verify attachment, discovery,
OPEN/OPEN_ACK, the first batch, acknowledgements, 20-minute timing, retries and
recovery after restarting either side.


For the 20-minute drift experiment, the sensor session timeout is the reporting
interval plus five minutes (25 minutes). The matching Pi collector accepts
intervals through twenty minutes and recovers after 22 minutes without new
DATA. Update the Pi collector before flashing this interval change. Compare
drift per elapsed hour as well as per batch; keep medium, supply, resistor and
probe position unchanged. Ten readings in each batch remain closely spaced.
