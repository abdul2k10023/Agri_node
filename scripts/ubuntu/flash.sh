#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

ROLE=
MOUNT_PATH=
while (($#)); do
    case "$1" in
        --role) (($# >= 2)) || die '--role needs a value'; normalize_role "$2"; shift 2 ;;
        --mount) (($# >= 2)) || die '--mount needs a path'; MOUNT_PATH=$2; shift 2 ;;
        -h|--help) echo 'Usage: bash scripts/ubuntu/flash.sh --role sender|receiver --mount /media/user/UF2'; exit 0 ;;
        *) die "Unknown option: $1" ;;
    esac
done
require_linux
[[ -n $ROLE && -n $MOUNT_PATH ]] || die '--role and --mount are required.'
MOUNT_PATH=$(realpath -e -- "$MOUNT_PATH")
[[ -f "$MOUNT_PATH/INFO_UF2.TXT" ]] || die 'No UF2 bootloader marker at this mount path; double-reset the board.'
lock_workspace
image="$LINUX_BUILD_ROOT/$ROLE/zephyr/zephyr.uf2"
[[ -f $image ]] || die "Build the $ROLE firmware first."
cat -- "$MOUNT_PATH/INFO_UF2.TXT"
cp -- "$image" "$MOUNT_PATH/zephyr.uf2"
# The UF2 drive can disappear immediately after the copy, so do not resolve it again.
sync
echo 'UF2 copied. The board should reboot and its bootloader drive disappear.'
