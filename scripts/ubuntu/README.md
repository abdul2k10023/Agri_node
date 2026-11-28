# Ubuntu scripts

Ubuntu 22.04 and 24.04 LTS are supported setup targets. On 22.04, the installer
uses a separate Python 3.12; 24.04 supplies Python 3.12 by default. Newer releases need
Python 3.12 or newer and compatible Zephyr dependencies; they have not been
tested. These scripts target x86_64 and ARM64 Linux hosts, with the ARM Zephyr
toolchain for the Pro Micro nRF52840. ARM64 omits the x86-only multilib packages.

Run as a normal user from the repository root. Only package installation uses
sudo (including repository setup when needed). No virtual-environment activation or permanent PATH changes are required.
All examples invoke Bash explicitly, so executable file permissions are optional.

## Setup

```bash
bash scripts/ubuntu/install.sh
# Equivalent setup entry point:
bash scripts/ubuntu/setup.sh
```

The installer installs Ubuntu host packages, creates `.venv-linux`, installs
west 1.5.0, obtains the pinned Zephyr v4.4.0 dependencies from `firmware/west.yml`,
installs base Python requirements plus pySerial, and installs SDK 1.0.1 with
`arm-zephyr-eabi`. CMake 3.28+ and Ninja are installed inside the Linux venv so
the project does not depend on an older system CMake. SDK downloads go under
`.tools/linux`; west may reuse an already registered Linux SDK of the requested
version. Setup does not compile or flash firmware. Rerunning setup reuses the
workspace and downloads, and refreshes the requested packages.

Optional flags:

```bash
# Also install Zephyr's broader Python tooling:
bash scripts/ubuntu/install.sh --full-tooling
# Skip apt when host packages have already been installed:
bash scripts/ubuntu/install.sh --skip-host-tools
```

### Ubuntu 22.04 and Python selection

Setup first looks for `python3.12`, then a default `python3` that is at least
3.12. If neither is available on Ubuntu 22.04, setup adds the third-party
[deadsnakes PPA](https://launchpad.net/~deadsnakes/+archive/ubuntu/ppa) and installs
`python3.12`, `python3.12-venv`, and `python3.12-dev` alongside system Python.
The selected interpreter creates `.venv-linux`; pip installs project tools only
inside that environment. It does not change `/usr/bin/python3`, use
update-alternatives, or replace Ubuntu's Python 3.10. The PPA remains configured
for package updates. `--skip-host-tools` also skips adding the PPA/installing
Python, so a suitable interpreter and its venv support must already be present.

After the earlier Python-version failure, update this checkout and simply rerun:

```bash
bash scripts/ubuntu/install.sh
```

Already installed host packages are reused. An existing incomplete or outdated
`.venv-linux` is not deleted automatically; inspect it if setup reports a problem.
The Ubuntu 22.04 apt/PPA installation still needs verification on an Ubuntu host.

Do not run the entire installer with sudo. It does not repair/reset downloaded
Git repositories automatically. Inspect and repair interrupted checkouts before
rerunning setup. System Python, installed pySerial source, and Windows scripts
are not modified by these project scripts.

Host prerequisites and SDK workflow follow the upstream documentation:
[Linux dependencies](https://docs.zephyrproject.org/latest/develop/getting_started/installation_linux.html)
and [west SDK commands](https://docs.zephyrproject.org/latest/develop/west/zephyr-cmds.html).

## Build (run yourself)

```bash
bash scripts/ubuntu/build.sh --role receiver
bash scripts/ubuntu/build.sh --role sender
```

The default role is sender. The scripts combine `prj.conf` with `receiver.conf`
or `sender.conf` and keep independent CMake caches. Outputs:

| Role | UF2 |
| --- | --- |
| Sender | `build/linux/sender/zephyr/zephyr.uf2` |
| Receiver | `build/linux/receiver/zephyr/zephyr.uf2` |

```bash
# Delete both Linux role outputs and rebuild only Receiver:
bash scripts/ubuntu/build-clean.sh --role receiver
# Equivalent:
bash scripts/ubuntu/build.sh --role receiver --pristine
# Delete both Linux role outputs without building:
bash scripts/ubuntu/clean.sh
```

Linux cleanup is limited to `build/linux`, refuses symbolic links in the build
tree, and keeps Windows outputs, dependencies, the SDK and Python environments.
The existing Windows clean/build-clean scripts remove the whole `build` folder,
which also removes Linux outputs if the same checkout is shared.

## Flash over USB

Double-reset the board into its UF2 bootloader. Ubuntu Desktop normally mounts
it under `/media/$USER/<volume-name>`. On a headless system, mount the bootloader
volume first. Check that it contains `INFO_UF2.TXT`, then use the actual path:

```bash
bash scripts/ubuntu/flash.sh --role receiver --mount "/media/$USER/UF2_VOLUME"
bash scripts/ubuntu/flash.sh --role sender --mount "/media/$USER/UF2_VOLUME"
```

Flash one board at a time with the corresponding role. Both `--role` and
`--mount` are mandatory. The script checks the UF2 marker and copies the selected
Linux image; it does not partition, format or mount disks. The volume can
disappear after copying because the board reboots. A successful copy alone does
not validate that the firmware runs. Confirm LED/serial output after flashing.

## Serial console and permissions

```bash
sudo usermod -aG dialout "$USER"
```

Log out and back in before using the new group membership. Do not run the
monitor as root. List ports, then select the board's application port:

```bash
bash scripts/ubuntu/monitor.sh
bash scripts/ubuntu/monitor.sh --port /dev/ttyACM0
# A stable /dev/serial/by-id/... path is also accepted.
```

The monitor asserts DTR and uses 115200 baud. Exit with Esc, or Ctrl+T followed
by Q. Close it before resetting/flashing. If the port is busy, close other
monitors and check whether ModemManager is probing the board; no services are
disabled automatically. A headless UF2 mount also needs write permission for
your normal user.

## Windows and Linux coexistence

Prefer a separate native Linux clone, especially under WSL. Do not copy a
Windows venv or CMake cache into a Linux environment. Linux uses `.venv-linux`
and `.tools/linux` and does not use `.venv/Scripts/python.exe` or the Windows SDK.
The scripts enforce LF endings via `.gitattributes`.

Dependency sources under `deps` and west metadata under `.west` are shared if
you use the same checkout. Linux install/build/clean/flash serialize using
`.workspace-linux.lock`; this advisory lock does not coordinate with Windows
PowerShell locks. Do not run Windows and Linux workspace operations concurrently.
Shared source changes and branch switches affect both operating systems.

Only shell syntax and local non-build checks have been performed for these
scripts. Ubuntu package installation, SDK downloads, compilation, flashing and
serial hardware access still need verification on the target Ubuntu host.
