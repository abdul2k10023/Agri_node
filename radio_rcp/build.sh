#!/usr/bin/env bash
set -euo pipefail
transport=usb
while (($#)); do
    case "$1" in
        --transport)
            (($# >= 2)) || { echo '--transport needs usb or uart.' >&2; exit 1; }
            transport=${2,,}
            [[ $transport == usb || $transport == uart ]] || {
                echo 'Transport must be usb or uart.' >&2; exit 1;
            }
            shift 2 ;;
        -h|--help) echo 'Usage: bash radio_rcp/build.sh [--transport usb|uart]'; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done
[[ $(uname -s) == Linux ]] || { echo 'Use build.ps1 on Windows.' >&2; exit 1; }
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
python="$project_root/.venv-linux/bin/python"
[[ -x $python && -f "$project_root/deps/zephyr/VERSION" ]] || {
    echo 'Linux setup is missing; see radio_rcp/README.md.' >&2
    exit 1
}
exec 9>"$project_root/.workspace-linux.lock"
flock -n 9 || { echo 'Another Linux workspace operation is running.' >&2; exit 1; }
export PATH="$project_root/.venv-linux/bin:$PATH"
export ZEPHYR_BASE="$project_root/deps/zephyr"
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export PYTHONUTF8=1
if [[ -f "$project_root/.tools/linux/zephyr-sdk-1.0.1/sdk_version" ]]; then
    export ZEPHYR_SDK_INSTALL_DIR="$project_root/.tools/linux/zephyr-sdk-1.0.1"
else
    unset ZEPHYR_SDK_INSTALL_DIR
fi
cd -- "$project_root"
[[ $("$python" -m west config --local manifest.path) == radio_rcp ]] || {
    echo 'Run bash radio_rcp/setup.sh to select the RCP dependency manifest.' >&2
    exit 1
}
build_directory="$project_root/build/linux/radio_rcp/$transport"
arguments=(-m west build -p auto -b promicro_nrf52840/nrf52840/uf2
    -d "$build_directory" radio_rcp)
if [[ ! -f "$build_directory/build.ninja" ]]; then
    arguments+=(-- -GNinja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "-DRCP_TRANSPORT=$transport")
fi
"$python" "${arguments[@]}"
image="$build_directory/zephyr/zephyr.uf2"
[[ -f $image ]] || { echo 'RCP UF2 missing after build.' >&2; exit 1; }
printf 'RCP UF2 ready: %s\n' "$image"
