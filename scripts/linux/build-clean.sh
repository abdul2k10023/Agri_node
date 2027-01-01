#!/usr/bin/env bash
set -euo pipefail
if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    echo 'Usage: bash scripts/linux/build-clean.sh'
    exit 0
fi
exec bash "$(dirname -- "${BASH_SOURCE[0]}")/build.sh" --pristine "$@"
