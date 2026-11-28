#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

ROLE=sender
PRISTINE=false
while (($#)); do
    case "$1" in
        --role) (($# >= 2)) || die '--role needs a value'; normalize_role "$2"; shift 2 ;;
        --pristine) PRISTINE=true; shift ;;
        -h|--help) echo 'Usage: bash scripts/ubuntu/build.sh [--role sender|receiver] [--pristine]'; exit 0 ;;
        *) die "Unknown option: $1" ;;
    esac
done
require_linux
lock_workspace
require_environment
cd -- "$PROJECT_ROOT"
if $PRISTINE; then clean_linux_build; fi
build_directory="$LINUX_BUILD_ROOT/$ROLE"
arguments=(-m west build -p auto -b "$PROJECT_BOARD" -d "$build_directory" firmware)
if [[ ! -f "$build_directory/build.ninja" ]]; then
    arguments+=(-- -GNinja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "-DEXTRA_CONF_FILE=$ROLE.conf")
fi
"$PROJECT_PYTHON" "${arguments[@]}"
image="$build_directory/zephyr/zephyr.uf2"
[[ -f $image ]] || die 'Build did not produce zephyr.uf2.'
printf 'UF2 ready: %s\n' "$image"
