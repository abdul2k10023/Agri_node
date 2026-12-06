#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ $(id -u) != 1000 || $(id -g) != 1000 ]]; then
    printf 'This rule is configured for UID/GID 1000; adjust it before installing.\n' >&2
    exit 1
fi
sudo install -d /mnt/uf2
sudo install -m 0644 "$script_dir/99-nicenano.rules" /etc/udev/rules.d/99-nicenano.rules
sudo udevadm control --reload-rules
# Apply only to an attached matching UF2 device, not all block devices.
while IFS= read -r device; do
    [[ -n "$device" ]] || continue
    sudo udevadm trigger --action=add "/sys/class/block/${device##*/}"
done < <(lsblk -rno PATH,LABEL | awk '$2 == "NICENANO" {print $1}')
sudo udevadm settle
printf 'UF2 automount rule installed. Check: findmnt /mnt/uf2\n'
