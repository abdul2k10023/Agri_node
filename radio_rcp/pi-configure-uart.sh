#!/usr/bin/env bash
# Run on Raspberry Pi OS / Pi Zero 2 W, as root. Does not install OTBR or reboot.
set -euo pipefail
[[ $EUID -eq 0 ]] || { echo 'Run with sudo on the Pi.' >&2; exit 1; }
model=$(tr -d '\0' < /proc/device-tree/model)
[[ $model == 'Raspberry Pi Zero 2 W'* ]] || {
    echo "Unexpected model: $model" >&2; exit 1;
}
backup=$(mktemp -d /var/backups/moist-node-uart.XXXXXXXX)
systemctl is-enabled hciuart.service serial-getty@ttyS0.service \
    serial-getty@ttyAMA0.service > "$backup/services-before.txt" || true
python3 - "$backup" <<'PY'
import pathlib
import re
import shutil
import sys

config = pathlib.Path('/boot/firmware/config.txt')
cmdline = pathlib.Path('/boot/firmware/cmdline.txt')
text = config.read_text()
original_cmdline = cmdline.read_text()
if len(original_cmdline.splitlines()) != 1:
    raise SystemExit('Expected a single-line boot command line; no boot files changed')
if re.search(r'^\s*enable_uart\s*=\s*0\s*(?:#.*)?$', text, re.M):
    raise SystemExit('Conflicting enable_uart=0; no boot files changed')
if re.search(r'^\s*dtoverlay\s*=\s*(?:miniuart-bt|pi3-miniuart-bt)\b', text, re.M):
    raise SystemExit('Conflicting Bluetooth UART overlay; no boot files changed')
tokens = original_cmdline.split()
tokens = [t for t in tokens if not any(t.startswith(prefix) for prefix in (
    'console=serial0,', 'console=ttyS0,', 'console=ttyAMA0,'))]
if 'console=tty1' not in tokens:
    raise SystemExit('Expected display console missing; no boot files changed')
backup = pathlib.Path(sys.argv[1])
shutil.copy2(config, backup / 'config.txt')
shutil.copy2(cmdline, backup / 'cmdline.txt')
block = '[all]\n# GPIO UART for OpenThread RCP; Bluetooth disabled.\nenable_uart=1\ndtoverlay=disable-bt\n'
if block not in text:
    config.write_text(text.rstrip() + '\n\n' + block)
cmdline.write_text(' '.join(tokens) + '\n')
print('Configured GPIO UART; display console and other boot options preserved.')
PY
systemctl disable --now hciuart.service serial-getty@ttyS0.service serial-getty@ttyAMA0.service
sync
printf 'Backup directory: %s\n' "$backup"
echo 'UART configuration saved. Reboot is required but was NOT performed.'
