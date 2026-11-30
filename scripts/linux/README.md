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
