#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

FULL_TOOLING=false
HOST_TOOLS=true
for argument in "$@"; do
    case "$argument" in
        --full-tooling) FULL_TOOLING=true ;;
        --skip-host-tools) HOST_TOOLS=false ;;
        -h|--help)
            echo 'Usage: bash radio_rcp/setup.sh [--full-tooling] [--skip-host-tools]'
            exit 0 ;;
        *) die "Unknown option: $argument" ;;
    esac
done
require_linux
[[ $EUID -ne 0 ]] || die 'Run as your normal user; only apt uses sudo.'
[[ -r /etc/os-release ]] || die 'Cannot identify this Linux distribution.'
source /etc/os-release
[[ $ID == ubuntu ]] || die 'This installer targets Ubuntu; install dependencies manually elsewhere.'
lock_workspace
cd -- "$PROJECT_ROOT"

find_project_python() {
    local candidate
    for candidate in python3.12 python3; do
        if command -v "$candidate" >/dev/null &&
            "$candidate" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 12) else 1)' 2>/dev/null; then
            command -v "$candidate"
            return 0
        fi
    done
    return 1
}

if $HOST_TOOLS; then
    packages=(git python3 python3-dev python3-venv cmake ninja-build gperf
        device-tree-compiler wget curl xz-utils file make gcc g++ ccache
        dfu-util libsdl2-dev libmagic1 util-linux ca-certificates)
    if [[ $(uname -m) == x86_64 ]]; then
        packages+=(gcc-multilib g++-multilib)
    fi
    sudo apt-get update
    sudo apt-get install -y --no-install-recommends "${packages[@]}"
fi
if ! host_python=$(find_project_python); then
    if [[ ${VERSION_ID:-} == 22.04 ]] && $HOST_TOOLS; then
        echo 'Ubuntu 22.04: installing separate Python 3.12 from the deadsnakes PPA.'
        sudo apt-get install -y --no-install-recommends software-properties-common
        sudo add-apt-repository -y ppa:deadsnakes/ppa
        sudo apt-get update
        sudo apt-get install -y --no-install-recommends python3.12 python3.12-venv python3.12-dev
        host_python=$(find_project_python) || die 'Python 3.12 installation failed; check apt output above.'
    else
        die 'Python 3.12+ not found. On Ubuntu 22.04, rerun without --skip-host-tools to install Python 3.12 alongside system Python.'
    fi
fi
printf 'Project Python: %s\n' "$host_python"
if [[ ! -x "$PROJECT_PYTHON" ]]; then
    [[ ! -e "$PROJECT_ROOT/.venv-linux" ]] || die 'Existing .venv-linux is incomplete; inspect it before retrying.'
    "$host_python" -m venv "$PROJECT_ROOT/.venv-linux"
fi
"$PROJECT_PYTHON" -c 'import sys; assert sys.version_info >= (3, 12), "Existing Linux venv needs Python 3.12+"'
set_project_environment
"$PROJECT_PYTHON" -m pip install --disable-pip-version-check --prefer-binary \
    'west==1.5.0' 'cmake>=3.28,<5' 'ninja>=1.10' pyserial

if [[ ! -d "$PROJECT_ROOT/.west" ]]; then
    "$PROJECT_PYTHON" -m west init -l radio_rcp
fi
workspace=$("$PROJECT_PYTHON" -m west topdir)
[[ $(realpath -- "$workspace") == "$PROJECT_ROOT" ]] || die 'west resolved a different workspace.'
manifest_path=$("$PROJECT_PYTHON" -m west config --local manifest.path)
if [[ $manifest_path != radio_rcp ]]; then
    "$PROJECT_PYTHON" -m west config --local manifest.path radio_rcp
fi
"$PROJECT_PYTHON" -m west update --narrow --fetch-opt=--depth=1

requirements=(-r "$PROJECT_ZEPHYR/scripts/requirements-base.txt")
if $FULL_TOOLING; then
    requirement_lines=$("$PROJECT_PYTHON" -m west packages pip)
    requirements=()
    while IFS= read -r line; do
        [[ $line == '-r '* ]] || die "Unexpected requirement: $line"
        requirements+=(-r "${line#-r }")
    done <<< "$requirement_lines"
fi
"$PROJECT_PYTHON" -m pip install --disable-pip-version-check --prefer-binary "${requirements[@]}"

required_sdk=$(tr -d '\r\n' < "$PROJECT_ZEPHYR/SDK_VERSION")
[[ $required_sdk == "$PROJECT_SDK_VERSION" ]] || die "Expected SDK $PROJECT_SDK_VERSION; Zephyr requires $required_sdk."
mkdir -p -- "$PROJECT_ROOT/.tools/linux"
"$PROJECT_PYTHON" -m west sdk install --version "$PROJECT_SDK_VERSION" \
    --install-dir "$PROJECT_SDK" --gnu-toolchains arm-zephyr-eabi
printf '\nSetup complete. Next: bash radio_rcp/build.sh\n'
printf 'OTBR must have access to the USB serial device on the Pi; see README.md.\n'
