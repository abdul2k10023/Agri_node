#!/usr/bin/env bash
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    echo 'Usage: bash scripts/linux/flash.sh --mount /media/user/UF2_VOLUME'
    exit 0
fi
[[ $# == 2 && $1 == --mount && -n $2 ]] || die 'Specify --mount with the UF2 volume path.'
require_linux
lock_workspace
[[ -f $UF2_IMAGE ]] || die 'Run bash scripts/linux/build.sh first.'
mount_path=$(realpath -e -- "$2") || die "Mount path not found: $2"
mountpoint -q -- "$mount_path" && [[ -f "$mount_path/INFO_UF2.TXT" ]] ||
    die 'Double-reset the moisture board and specify its mounted UF2 volume.'
cat -- "$mount_path/INFO_UF2.TXT"
cp -- "$UF2_IMAGE" "$mount_path/zephyr.uf2"
sync
printf 'Moisture firmware copied. The board should reboot.\n'
