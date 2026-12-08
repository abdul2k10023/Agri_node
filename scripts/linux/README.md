# Linux moisture firmware scripts

Run from the Agri_node checkout on the `nrf_moisture_node` branch:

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
The UF2 image is at `build/linux/moisture/zephyr/zephyr.uf2`. Use
`build-clean.sh` for a pristine build or `clean.sh` to remove that build
directory.


Current network measurement: SENSE P0.02/AIN0, COMP VDD/2, TIMER2 at 16 MHz,
10 ms discharge. Sends ten raw charge times every 30 seconds; medium labels
and changeovers exist only on sensor_debug. Build/flash the matching firmware
before expecting DATA in the updated Pi collector.

On a PC already configured with the optional NICENANO automount rule, use:

```bash
bash scripts/linux/flash.sh --mount /mnt/uf2
```

This path is a machine preference, not a required setup step.
