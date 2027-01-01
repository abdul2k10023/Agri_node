#!/usr/bin/env bash
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    echo 'Usage: bash scripts/linux/monitor.sh [--port /dev/ttyACM0]'
    exit 0
fi
[[ $# == 0 || ( $# == 2 && $1 == --port && -n $2 ) ]] ||
    die 'Specify a serial device with --port, or omit it to list ports.'
require_linux
[[ -x $PROJECT_PYTHON ]] || die 'Run bash scripts/linux/install.sh first.'
if (($# == 0)); then
    "$PROJECT_PYTHON" -m serial.tools.list_ports -v
    exit 0
fi
[[ -c $2 ]] || die "Serial device not found: $2"
printf 'Press Esc to quit.\n'
exec "$PROJECT_PYTHON" -m serial.tools.miniterm --dtr 1 --exit-char 27 "$2" 115200
