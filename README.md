# Moist Node - Pro Micro nRF52840

Zephyr starter firmware for a Pro Micro / SuperMini nRF52840 clone with an
existing UF2 bootloader. It blinks the onboard LED, prints status over USB, and
runs as either a sensor sender or a sensor receiver, selected during the build. It
uses direct Thread discovery and a handshake to deliver a filtered average charge time
and corresponding moisture percentage every
five minutes. This experimental branch does not require a Pi or OTBR. BLE is not enabled.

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

## Ubuntu/Linux quick start

Run these commands from the project folder as your normal user. Setup uses sudo
only for host packages and, when needed on Ubuntu 22.04, repository setup. It
installs Python 3.12 alongside the system Python on 22.04; Ubuntu 24.04 provides
Python 3.12 by default. The system `python3` is not replaced.

```bash
# Install host tools, Python environment, Zephyr dependencies and ARM SDK:
bash scripts/ubuntu/install.sh
# setup.sh is an equivalent entry point.

# Build the receiver and sender into separate directories:
bash scripts/ubuntu/build.sh --role receiver
bash scripts/ubuntu/build.sh --role sender
```

| Role | Linux firmware output |
| --- | --- |
| Receiver | `build/linux/receiver/zephyr/zephyr.uf2` |
| Sender | `build/linux/sender/zephyr/zephyr.uf2` |

### Flash on Linux

Connect one board with a USB data cable, then double-reset it into its UF2
bootloader. Find the mounted volume containing `INFO_UF2.TXT`, normally under
`/media/$USER/` on Ubuntu Desktop. Substitute its actual path below; the volume
name is not necessarily `UF2_VOLUME`. On a headless system, mount the volume
with write access for your user first.

```bash
# Flash the receiver board:
bash scripts/ubuntu/flash.sh --role receiver --mount "/media/$USER/UF2_VOLUME"
# Connect the sender board, enter its bootloader, and use its actual mount path:
bash scripts/ubuntu/flash.sh --role sender --mount "/media/$USER/UF2_VOLUME"
```

The script copies the selected UF2 without replacing the bootloader. The board
should reboot and its UF2 drive disappear. You can also copy the corresponding
UF2 from the table manually. Start the receiver first, then the sender.

### Monitor and clean on Linux

```bash
# Grant serial access once, then log out and back in:
sudo usermod -aG dialout "$USER"

# List serial ports, then select the board's application port:
bash scripts/ubuntu/monitor.sh
bash scripts/ubuntu/monitor.sh --port /dev/ttyACM0

# Remove both Linux role outputs and rebuild only the receiver:
bash scripts/ubuntu/build-clean.sh --role receiver
# Remove Linux outputs without rebuilding:
bash scripts/ubuntu/clean.sh
```

Exit the monitor with Esc, or Ctrl+T followed by Q. Close it before reflashing.
Linux uses `.venv-linux`, `.tools/linux`, and `build/linux/`; Linux cleanup keeps
Windows build outputs. Windows cleanup removes all of `build/`, including Linux
outputs. Do not run Windows and Linux workspace operations concurrently in a
shared checkout. See the [detailed Ubuntu guide](scripts/ubuntu/README.md) for
setup flags, permissions, and troubleshooting. Ubuntu installation and hardware
operation still need verification on the target host.

## Windows: install once after cloning

For Ubuntu, use the separate [Ubuntu scripts and setup guide](scripts/ubuntu/README.md).
They support both sender and receiver builds, with Linux-specific environments
and output directories. The commands below are for Windows.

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
# Build each role into its own output directory. Sender is the default.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Role Sender
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Role Receiver

# Delete the old build and rebuild from scratch.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-clean.ps1 -Role Sender

# Delete build outputs without rebuilding.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\clean.ps1
```

Outputs: **`build/sender/zephyr/zephyr.uf2`** and **`build/receiver/zephyr/zephyr.uf2`**.
Cleaning (including build-clean or -Pristine) removes all of `build/`, including both role outputs; downloaded dependencies and tools are kept.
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
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive F: -Role Receiver
```

The helper copies the application UF2 to the drive. The board should reboot,
the drive should disappear, and the LED should blink. The existing bootloader
is preserved. Use `-Role Sender` for the sensor board. Alternatively, drag the corresponding role UF2 onto the drive.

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

## Sender/receiver experiment on sensor_node

This branch uses one codebase with mutually exclusive build roles. The Pi/SRP
child-node implementation is preserved on `nrf_moisture_node` at commit `28c139e`.
`master` is unchanged. There is no separate repository or receiver branch.

| Role | Thread device | Compiled sources | Behaviour |
| --- | --- | --- | --- |
| Sender | Always-awake MTD child | `thread_comm.c`, `moisture.c` | Discover receiver, handshake, filter ten readings and send average/percentage. |
| Receiver | FTD, router/leader capable | `thread_receiver.c` | Form/join the network, open sessions, acknowledge and print readings. No sensor worker or GPIO initialization. |

`firmware/Kconfig` defines a role choice: `CONFIG_SENSOR_SENDER` or
`CONFIG_SENSOR_RECEIVER`. `sender.conf` and `receiver.conf` select that choice
and the corresponding Thread device type. `prj.conf` provides shared network
credentials. CMake compiles only the role-specific implementation. Both expose
`thread_comm_init()` and `thread_comm_poll()` to the common main loop.

### Build and flash (run these yourself)

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Role Receiver
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Role Sender

# Put each board into its UF2 bootloader; substitute the correct drive letter.
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive F: -Role Receiver
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\flash.ps1 -Drive G: -Role Sender
```

Outputs and CMake caches are separated under `build/receiver` and `build/sender`.
The flash wrapper requires an explicit role to select the intended image. No
build was run when implementing this change. `build-clean.ps1 -Role Receiver`
clears both output directories and rebuilds only Receiver. Normal incremental
builds preserve the other role's output.

For direct west use, select a separate directory and configuration:

```powershell
.\.venv\Scripts\python.exe -m west build -b promicro_nrf52840/nrf52840/uf2 -d build/sender firmware -- -DEXTRA_CONF_FILE=sender.conf
.\.venv\Scripts\python.exe -m west build -b promicro_nrf52840/nrf52840/uf2 -d build/receiver firmware -- -DEXTRA_CONF_FILE=receiver.conf
```

Start one receiver first, then one or more senders. A receiver alone can become
leader. A sender cannot form a network alone; it must attach to a parent. Both
roles use the same lab network settings from `prj.conf` and RAM-only Thread
settings. This is a demonstration network using a public test key, without
application authentication or encryption. Thread's standard network security
remains enabled. Dry/wet endpoints are static; automatic calibration is not implemented.

### Discovery and packet exchange

No static receiver address, SRP service or Raspberry Pi is needed. While
attached without a session, each sender multicasts DISCOVER within the Thread
mesh (`ff03::1`, UDP 4242), at most once every five seconds. The receiver replies
to the sender's IPv6 address/port with OPEN. All subsequent traffic is unicast.

```text
sender -> multicast: DISCOVER version=1 node=0123456789abcdef
receiver -> sender:  OPEN version=1 request=42 interval_ms=300000
sender -> receiver:  OPEN_ACK version=1 request=42 session=123 interval_ms=300000 node=0123456789abcdef
sender -> receiver:  DATA version=2 node=0123456789abcdef session=123 seq=1 status=0 average_us=640 moisture_pct=42
receiver -> sender:  DATA_ACK session=123 seq=1
```

Packets are ASCII, without a terminating NUL or newline. Fields must use the
exact order shown. The sender's random session ID correlates packets; it does
not authenticate the receiver. Identical OPEN retries do not restart sampling.
The receiver recovers a missing OPEN_ACK by repeating the same OPEN request.
It tracks up to eight senders, validates the node/session/endpoint, acknowledges
duplicate DATA packets, and prints each accepted sequence only once:

```text
Thread RX DATA version=2 node=0123456789abcdef session=123 seq=1 status=0 average_us=640 moisture_pct=42
```

USB printing does not control receiving or acknowledgements. Packets received
while no terminal is open are acknowledged but not saved for later display.
The receiver does not measure moisture or periodically send its own readings.
Use one receiver in this experiment; competing receivers are not coordinated.

### Sampling and recovery

Each sender collects the first batch after OPEN, then every five minutes using
uptime deadlines. A separate Zephyr worker collects ten consecutive charge
measurements without holding the OpenThread mutex. Existing pins are preserved:
SENSE P0.22, CHARGE P0.20, DISCHARGE P0.24. Each measurement retains its existing
discharge/charge sequence and timeout. Failed samples are excluded before filtering.

### Moisture calculation and DATA version 2

The worker sorts a copy of the ten readings, excluding negative failures. Q1 and
Q3 are medians of the lower and upper halves; an odd count excludes its central
reading from both halves. With ten valid readings, Q1 is the third sorted value
and Q3 the eighth. It computes `IQR = Q3 - Q1` and
`margin = max(1.5 * IQR, 40 us)`. Only values inside the inclusive range
`Q1 - margin` through `Q3 + margin` are averaged. At least three valid and three
accepted readings are required. The average truncates to whole microseconds.

Only the final average is converted: `100 * (average_us - dry_us) / (wet_us - dry_us)`,
truncated and clamped to 0..100. Static endpoints in `moisture.h` are dry=30 us
(0%) and wet=1450 us (100%); wet must exceed dry. These define relative wetness,
not an absolute soil water-content percentage. No individual raw readings are sent.

For example, Q1=Q3=640 us gives IQR=0 and boundaries 600..680 us. Nearby 610/671 us
readings survive, while a 900 us spike is rejected if the quartiles stay at 640.
An average of 640 us gives 42%. Filtering uses only the current batch, so it adds
no deliberate delay or smoothing across batches. Sustained changes can appear
in the next report; brief real changes can be rejected along with interference.

DATA now uses `version=2`, `average_us` and `moisture_pct`; the five-value `us=`
format is removed. DISCOVER, OPEN and OPEN_ACK retain version 1; DATA_ACK is unchanged.
Update both sender and receiver firmware together: the receiver strictly accepts
DATA version 2. A version 1 receiver will not acknowledge the new format.
`status=0` means acquisition and processing succeeded. Negative status reports
an acquisition/filter/conversion error; a usable average/percentage may still
accompany partial acquisition failures. An unavailable average is `-1`, with
percentage `-1`; invalid endpoints can leave a valid average and percentage `-1`.
Local raw arrays and sample counts are not included in the radio packet.

Each batch has three total send attempts, five seconds apart, using the same
payload and sequence. After the last ACK wait it is dropped, and the next
scheduled batch is still attempted. A matching ACK refreshes the sender's
15-minute session timeout. Detach or timeout clears the session and restarts
discovery. Receiver entries expire after 16 minutes without valid traffic.
A receiver reboot that changes its IPv6 endpoint may require waiting for the
old sender session to expire. Neither readings nor sessions persist over reboot.
The radio stays awake; sleeping the worker is not sleepy-end-device operation.

Verify on hardware: receiver becomes leader, sender becomes child, OPEN/ACK
completes, one average and percentage appear, later batches follow five-minute deadlines, and
duplicate/retry and power-cycle recovery work. No build or radio test has yet
validated this experiment.

### Return to the previous implementation

After committing experimental changes, use:

```powershell
git switch nrf_moisture_node
```

That restores the Pi/SRP implementation and its original scripts. `master` is
also available, but it predates this saved baseline and was not merged or pushed
as part of this experiment. Generated build directories are not versioned;
reconfigure/clean as needed when changing branches.
