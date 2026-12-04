# Linux moisture firmware scripts

Run from the Agri_node checkout on the `sensor_debug` branch. This image prints
ten raw moisture charge times, the 1.5 x IQR filtered average (minimum margin
40 us) and one moisture
percentage over USB every two seconds; it does not use
OpenThread or radio communication. Measurement pins and logic are unchanged.

The current configuration enables `CONFIG_MOISTURE_SLOW_GPIO_TEST=y` instead:
three 15-second GPIO states for DC-voltage measurements, with no sampling.
See the main README for the pin/voltage table. Set the option to `n` and rebuild/
flash to return to the normal readings described above.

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
