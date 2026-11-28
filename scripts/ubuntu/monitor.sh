#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

PORT=
while (($#)); do
    case "$1" in
        --port) (($# >= 2)) || die '--port needs a path'; PORT=$2; shift 2 ;;
        -h|--help) echo 'Usage: bash scripts/ubuntu/monitor.sh [--port /dev/ttyACM0]'; exit 0 ;;
        *) die "Unknown option: $1" ;;
    esac
done
require_linux
[[ -x $PROJECT_PYTHON ]] || die 'Run install.sh first.'
if [[ -z $PORT ]]; then
    "$PROJECT_PYTHON" -m serial.tools.list_ports -v
    echo 'Connect with: bash scripts/ubuntu/monitor.sh --port /dev/ttyACM0'
    exit 0
fi
[[ -r $PORT && -w $PORT ]] || die 'Cannot access port. Check its path and dialout membership; log in again after group changes.'
echo 'Press Esc to exit. Alternative: Ctrl+T, release, then Q.'
exec "$PROJECT_PYTHON" -m serial.tools.miniterm "$PORT" 115200 --dtr 1 --exit-char 27
