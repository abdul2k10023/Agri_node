#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

transport=
mount_path=
while (($#)); do
    case "$1" in
        --transport)
            (($# >= 2)) || die '--transport needs usb or uart.'
            transport=${2,,}
            [[ $transport == usb || $transport == uart ]] || die 'Transport must be usb or uart.'
            shift 2 ;;
        --mount)
            (($# >= 2)) || die '--mount needs a path.'
            mount_path=$2
            shift 2 ;;
        -h|--help)
            echo 'Usage: bash radio_rcp/flash.sh --transport usb|uart --mount /media/user/UF2_VOLUME'
            exit 0 ;;
        *) die "Unknown option: $1" ;;
    esac
done
require_linux
[[ -n $transport && -n $mount_path ]] || die '--transport and --mount are required.'
lock_workspace
image="$LINUX_BUILD_ROOT/radio_rcp/$transport/zephyr/zephyr.uf2"
[[ -f $image ]] || die "RCP image missing. Run bash radio_rcp/build.sh --transport $transport first."
mount_path=$(realpath -e -- "$mount_path")
[[ -f "$mount_path/INFO_UF2.TXT" ]] || die 'No UF2 bootloader marker; double-reset the radio and check the mount path.'
cat -- "$mount_path/INFO_UF2.TXT"
cp -- "$image" "$mount_path/zephyr.uf2"
# The bootloader may disconnect immediately, so do not resolve its path again.
sync
printf '%s RCP UF2 copied. The board should reboot; verify OTBR communication afterwards.\n' "$transport"
