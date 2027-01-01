#!/usr/bin/env bash
source "$(dirname -- "${BASH_SOURCE[0]}")/common.sh"

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    echo 'Usage: bash scripts/linux/clean.sh'
    exit 0
fi
(($# == 0)) || die 'Unknown arguments.'
require_linux
lock_workspace
[[ $(realpath -m -- "$BUILD_DIR") == "$BUILD_DIR" ]] ||
    die 'Refusing to clean a build path that resolves through a symlink.'
rm -rf -- "$BUILD_DIR"
printf 'Cleaned %s\n' "$BUILD_DIR"
