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
            echo 'Usage: bash scripts/ubuntu/install.sh [--full-tooling] [--skip-host-tools]'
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
python3 -c 'import sys; assert sys.version_info >= (3, 12), "Python 3.12+ required; use Ubuntu 24.04 or newer"'
if [[ ! -x "$PROJECT_PYTHON" ]]; then
    [[ ! -e "$PROJECT_ROOT/.venv-linux" ]] || die 'Existing .venv-linux is incomplete; inspect it before retrying.'
    python3 -m venv "$PROJECT_ROOT/.venv-linux"
fi
"$PROJECT_PYTHON" -c 'import sys; assert sys.version_info >= (3, 12), "Existing Linux venv needs Python 3.12+"'
set_project_environment
"$PROJECT_PYTHON" -m pip install --disable-pip-version-check --prefer-binary \
    'west==1.5.0' 'cmake>=3.28,<5' 'ninja>=1.10' pyserial

if [[ ! -d "$PROJECT_ROOT/.west" ]]; then
    "$PROJECT_PYTHON" -m west init -l firmware
fi
workspace=$("$PROJECT_PYTHON" -m west topdir)
[[ $(realpath -- "$workspace") == "$PROJECT_ROOT" ]] || die 'west resolved a different workspace.'
[[ $("$PROJECT_PYTHON" -m west config --local manifest.path) == firmware ]] ||
    die 'This workspace must use firmware/west.yml.'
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
printf '\nSetup complete. Next: bash scripts/ubuntu/build.sh --role sender\n'
printf 'For serial access: sudo usermod -aG dialout "$USER", then log out and back in.\n'
