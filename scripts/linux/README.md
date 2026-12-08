# Linux moisture firmware scripts

Run from the Agri_node checkout on the `sensor_debug` branch. The current image
prints raw comparator charge times at 16 MHz (0.0625 us resolution) with
10 ms discharge. It cycles SOIL, DRY,
WATER, recording sixty seconds per medium with ten-second changeovers.
SENSE is P0.02/AIN0; see the main README for wiring and serial CSV logging.
It does not use OpenThread or radio communication.

```bash
bash scripts/linux/install.sh
bash scripts/linux/build.sh
```

The installer uses `firmware/west.yml` and keeps Python tools and the ARM SDK in
`.venv-linux` and `.tools/linux`. On Ubuntu it installs host dependencies via
apt. Use `--skip-host-tools` if they are already installed or managed on a
different distribution. Use `--full-tooling` for all west Python requirements.

Double-reset the moisture board, find its mounted UF2 volume, and run:

```bash
bash scripts/linux/flash.sh --mount "/media/$USER/ACTUAL_UF2_VOLUME"
bash scripts/linux/monitor.sh
bash scripts/linux/monitor.sh --port /dev/ttyACM0
```

Replace the example port with the device shown by the first monitor command.
The UF2 image is at `build/linux/moisture/zephyr/zephyr.uf2`. After switching
from a networking branch, run `bash scripts/linux/build-clean.sh` once yourself
to obtain a fresh debug-only build. Use
`build-clean.sh` for a pristine build or `clean.sh` to remove that build
directory.

## Optional: UF2 automount without a graphical login

This is a machine preference, not part of the standard fresh installation.
It is useful if the desktop does not mount the bootloader drive automatically.
Check `id` and `lsblk -f` first. The supplied rule assumes UID/GID 1000 and
the UF2 volume label `NICENANO`; edit `scripts/linux/99-nicenano.rules` for a
different label. The installer checks UID/GID; for other IDs update both the
rule and installer check before running it.

```bash
id
lsblk -f
bash scripts/linux/install-uf2-automount.sh
```

Enter the sudo password when requested. The installer creates `/mnt/uf2`,
installs `/etc/udev/rules.d/99-nicenano.rules`, reloads udev and triggers the
rule for attached NICENANO devices. It uses systemd-mount and supports one
matching board at a time. Avoid another desktop automounter mounting it elsewhere.

Double-reset the board into UF2 mode, then use the new path:

```bash
findmnt /mnt/uf2
bash scripts/linux/flash.sh --mount /mnt/uf2
```

The old `/media/$USER/NICENANO/` path is not used with this rule. The mount
normally disappears when the board reboots after flashing.

If copying reports an I/O error, check whether the bootloader rebooted into
the application before treating it as success or retrying:

```bash
journalctl -k -n 40 --no-pager
ls /dev/ttyACM*
bash scripts/linux/monitor.sh --port /dev/ttyACM0
```

A USB disconnect followed by the expected application USB device and firmware
banner supports a completed flash; an I/O error alone does not. Verify that
the banner matches the intended firmware. If the device remains in bootloader
mode or fails to appear, investigate the USB connection and image instead.

To remove this optional rule:

```bash
sudo rm /etc/udev/rules.d/99-nicenano.rules
sudo udevadm control --reload-rules
```
