#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"
if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    echo 'Usage: bash scripts/ubuntu/clean.sh (removes only build/linux)'
    exit 0
fi
(($# == 0)) || die 'clean.sh takes no arguments.'
require_linux
lock_workspace
clean_linux_build
