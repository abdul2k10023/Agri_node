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
10 ms discharge. Sends ten raw charge times every 20 minutes; medium labels
and changeovers exist only on sensor_debug. Build/flash the matching firmware
before expecting DATA in the updated Pi collector.

On a PC already configured with the optional NICENANO automount rule, use:

```bash
bash scripts/linux/flash.sh --mount /mnt/uf2
```

This path is a machine preference, not a required setup step.

## Calibration button

Connect a normally open switch between P1.11 and GND. With the probe dry in
air, make two short taps (each at most 350 ms, gap at most 350 ms). Two
150 ms flashes confirm dry calibration. In fully watered soil, hold for five
seconds. Five fast flashes (80 ms each) confirm wet calibration. Release to re-arm.

Each gesture samples ten times and saves the mean of valid charge times in
Zephyr settings. Three fast flashes indicate failure; the last saved pair is
retained. When both points exist, wet must exceed dry. Open the USB console
to see both references in units of 0.0001 µs (-1 means unset).
On the next Thread `OPEN`, the node appends the saved pair to its version 2
`OPEN_ACK`, for example `dry_1e4_us=13750 wet_1e4_us=14000`. Both values
use the console units. The fields are omitted unless
`0 <= dry < wet <= 100000000`. Recalibration during an open session is
announced at the next handshake.
