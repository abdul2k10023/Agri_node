#!/usr/bin/env bash
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

pristine=auto
case "${1:-}" in
    '') ;;
    --pristine) pristine=always ;;
    -h|--help) echo 'Usage: bash scripts/linux/build.sh [--pristine]'; exit 0 ;;
    *) die "Unknown option: $1" ;;
esac
(($# <= 1)) || die 'Expected at most one option.'
require_linux
lock_workspace
require_environment
cd -- "$PROJECT_ROOT"
[[ $("$PROJECT_PYTHON" -m west topdir) == "$PROJECT_ROOT" &&
   $("$PROJECT_PYTHON" -m west config --local manifest.path) == firmware ]] ||
    die 'Run bash scripts/linux/install.sh to select firmware/west.yml.'

args=(-m west build -p "$pristine" -b "$PROJECT_BOARD" -d "$BUILD_DIR" firmware)
if [[ $pristine == always || ! -f "$BUILD_DIR/build.ninja" ]]; then
    args+=(-- -GNinja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
fi
"$PROJECT_PYTHON" "${args[@]}"
[[ -f $UF2_IMAGE ]] || die 'Build did not produce zephyr.uf2.'
printf 'UF2 ready: %s\n' "$UF2_IMAGE"
