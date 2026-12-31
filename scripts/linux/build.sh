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
# Incremental builds can skip linking and its memory report.
"$PROJECT_PYTHON" - "$BUILD_DIR/zephyr" <<'PY'
from pathlib import Path
import re
import sys

output = Path(sys.argv[1])
link_map = (output / "zephyr.map").read_text()
regions = dict(re.findall(r"^(FLASH|RAM)\s+0x\w+\s+(0x\w+)", link_map, re.M))
ram = re.search(r"^\s*(0x\w+)\s+_image_ram_size\s*=", link_map, re.M)
for region, used in (("FLASH", (output / "zephyr.bin").stat().st_size),
                     ("RAM", int(ram[1], 16) if ram else None)):
    if used is not None and region in regions:
        capacity = int(regions[region], 16)
        print(f"{region}: {used:,} B / {capacity // 1024} KiB ({used / capacity:.2%})")
print(f"UF2 file: {(output / 'zephyr.uf2').stat().st_size:,} B")
PY
printf 'UF2 ready: %s\n' "$UF2_IMAGE"
