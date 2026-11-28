#!/usr/bin/env bash
# Sourced by the Ubuntu entry points; does not install or build anything.
set -euo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
PROJECT_PYTHON="$PROJECT_ROOT/.venv-linux/bin/python"
PROJECT_ZEPHYR="$PROJECT_ROOT/deps/zephyr"
PROJECT_SDK_VERSION=1.0.1
PROJECT_SDK="$PROJECT_ROOT/.tools/linux/zephyr-sdk-$PROJECT_SDK_VERSION"
PROJECT_BOARD=promicro_nrf52840/nrf52840/uf2
LINUX_BUILD_ROOT="$PROJECT_ROOT/build/linux"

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
        die 'Run bash scripts/ubuntu/install.sh first.'
    set_project_environment
}

normalize_role() {
    ROLE=${1,,}
    [[ $ROLE == sender || $ROLE == receiver ]] || die 'Role must be sender or receiver.'
}

clean_linux_build() {
    # Validate the exact target and refuse links before recursively removing it.
    python3 - "$PROJECT_ROOT" <<'PY'
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1]).resolve(strict=True)
build = root / "build"
target = build / "linux"
if build.is_symlink() or target.is_symlink():
    raise SystemExit("Refusing to clean through a symbolic link")
if not target.exists():
    print("Linux build directory is already clean.")
    raise SystemExit(0)
if not target.is_dir() or target.resolve() != root / "build" / "linux":
    raise SystemExit("Unexpected Linux build path")
if any(p.is_symlink() for p in target.rglob("*")):
    raise SystemExit("Refusing to clean a build containing symbolic links")
print(f"Removing {target}")
shutil.rmtree(target)
PY
}
