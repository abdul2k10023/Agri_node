#!/usr/bin/env bash
# Sourced by the Ubuntu entry points; does not install or build anything.
set -euo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
PROJECT_PYTHON="$PROJECT_ROOT/.venv-linux/bin/python"
PROJECT_ZEPHYR="$PROJECT_ROOT/deps/zephyr"
PROJECT_SDK_VERSION=1.0.1
PROJECT_SDK="$PROJECT_ROOT/.tools/linux/zephyr-sdk-$PROJECT_SDK_VERSION"
PROJECT_BOARD=promicro_nrf52840/nrf52840/uf2
BUILD_DIR="$PROJECT_ROOT/build/linux/moisture"
UF2_IMAGE="$BUILD_DIR/zephyr/zephyr.uf2"

die() { printf 'Error: %s\n' "$*" >&2; exit 1; }

require_linux() {
    [[ $(uname -s) == Linux ]] || die 'Run these scripts on Ubuntu Linux.'
}

lock_workspace() {
    command -v flock >/dev/null || die 'Install util-linux (flock) first.'
    exec 9>"$PROJECT_ROOT/.workspace-linux.lock"
    flock -n 9 || die 'Another Linux install/build/clean is using this workspace.'
}

set_project_environment() {
    export PATH="$PROJECT_ROOT/.venv-linux/bin:$PATH"
    export ZEPHYR_BASE="$PROJECT_ZEPHYR"
    export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
    export PYTHONUTF8=1
    if [[ -f "$PROJECT_SDK/sdk_version" ]]; then
        export ZEPHYR_SDK_INSTALL_DIR="$PROJECT_SDK"
    else
        # west sdk install may reuse a previously registered Linux SDK.
        unset ZEPHYR_SDK_INSTALL_DIR
    fi
}

require_environment() {
    [[ -x "$PROJECT_PYTHON" && -f "$PROJECT_ZEPHYR/VERSION" ]] ||
        die 'Run bash scripts/linux/install.sh first.'
    set_project_environment
}
