# Moist Node - Pro Micro nRF52840

Zephyr starter firmware for a Pro Micro / SuperMini nRF52840 clone with an
existing UF2 bootloader. It blinks the onboard LED, prints status over USB, and
joins an OpenThread network as an always-awake child. A Raspberry Pi application
discovers the sensor and opens a session to receive a filtered average charge time
and corresponding moisture percentage every
five minutes. The Pi needs OTBR and separate RCP radio firmware. BLE is not enabled.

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
    loop First batch after OPEN, then every five minutes
        S->>C: DATA version 2 (sequence, status, average time, percentage)
        C-->>S: DATA_ACK (session ID and sequence)
    end
```

### Application protocol, version 2

All packets are ASCII UDP datagrams without a terminating NUL or newline.
Fields must be in the exact order shown, with one space between fields.
Session, request and sequence fields are unsigned 32-bit integers. `status`,
`average_us` and `moisture_pct` are signed integers. The sensor owns the reporting
interval through `SAMPLE_INTERVAL_MS` in `firmware/src/thread_comm.c`, currently
300000 ms (five minutes). OPEN carries no interval; OPEN_ACK announces the
sensor's interval. To report every two minutes, set the sensor constant to
`120000U` and rebuild/flash. A compatible collector learns the interval for each
sensor without a matching hardcoded setting. DATA also uses version 2.

The Pi binds one UDP socket and retains that same source address/port:

```text
Pi -> sensor: OPEN version=2 request=42
sensor -> Pi: OPEN_ACK version=2 request=42 session=123 interval_ms=300000 node=0123456789abcdef
sensor -> Pi: DATA version=2 node=0123456789abcdef session=123 seq=1 status=0 average_us=640 moisture_pct=42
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

**Collector compatibility:** the separately maintained Pi collector and running
service need a coordinated update before using this firmware. Its current DATA
version 2 support alone is insufficient for the new version 2 handshake.

1. Accept SRP TXT `version=2` when resolving this firmware's service.
2. Send `OPEN version=2 request=NUMBER`, without `interval_ms`.
3. Parse `OPEN_ACK version=2`, capture its `interval_ms`, validate a supported
   positive interval (for example 1000..600000 ms), and store it per sensor
   session after validating the peer, node, request and session ID.
4. Replace the fixed eleven-minute missing-DATA timeout with the announced
   interval plus 120000 ms (two minutes). Five-minute reporting then gets a
   seven-minute timeout; two-minute reporting gets four minutes. Measure the
   deadline from the last accepted DATA, with OPEN_ACK as the initial baseline;
   repeated ACKs must not keep extending a deadline when DATA is missing.
5. On timeout, retry the same OPEN every five seconds until acknowledged. A
   rebooted sensor creates a new session and sends its first fresh batch after
   OPEN; an identical OPEN in an existing session does not reset its schedule.

Keep DATA version 2 validation, duplicate handling, DATA_ACK, logs and systemd
startup. The collector already supports `average_us` and `moisture_pct`; the
DATA packet format is unchanged by the handshake update. To support older
firmware too, select the handshake from each service's advertised TXT version
rather than sending version 1 OPEN to a version 2 sensor. The experimental
`sensor_node` branch still uses its own version 1 control handshake.

This sensor-only change does not modify or deploy the Pi collector. After its
matching code is updated, restart `sensor-collector.service` to load it.

### Moisture calculation

Each batch collects ten raw charging times with the existing GPIO/timing logic.
Exclude negative failures and sort a copy. Q1 and Q3 are medians of the lower
and upper halves; for an odd valid count, exclude the central value from both
halves. With ten valid readings, Q1 is the third sorted value and Q3 the eighth.
Compute `IQR = Q3 - Q1` and `margin = max(1.5 * IQR, 40 us)`. Average only values
inside the inclusive range `Q1 - margin` through `Q3 + margin`. At least three
valid and three accepted readings are required; otherwise the result is invalid.
Quartiles retain half-microsecond precision; the average truncates to whole us.

Only that average is converted: `100 * (average_us - dry_us) / (wet_us - dry_us)`,
truncated and clamped to 0..100. The static endpoints in `moisture.h` are dry=30 us
(0%) and wet=1450 us (100%); wet must exceed dry. These define relative wetness,
not an absolute soil water-content percentage. Automatic calibration is not implemented.

For Q1=Q3=640 us, IQR=0 and the minimum margin gives boundaries 600..680 us:
610/640/671 us are accepted, while a 900 us spike is rejected if the quartiles
stay at 640. An average of 640 us gives 42%. The minimum margin applies whenever
1.5 x IQR is below 40 us, not only when IQR is zero.

Each batch is filtered independently, without smoothing across previous batches
or adding a deliberate delay. Sustained changes can appear in the next report;
brief real changes can be rejected along with interference. Network reports
remain five minutes apart; only `sensor_debug` uses a two-second interval.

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
five-minute uptime deadlines, with about one-second polling granularity. Each
batch contains ten consecutive measurements, retaining the existing 20 ms
discharge and 10 microsecond release delay for each sample. No extra five-minute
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
OPEN/OPEN_ACK, the first batch, acknowledgements, five-minute timing, retries and
recovery after restarting either side.
