#!/usr/bin/env bash
set -euo pipefail

check_only=0
if [[ "${1:-}" == "--check" ]]; then
    check_only=1
fi

required_commands=(
    cygpath
    cygcheck
    candle
    light
    heat
    meson
    ninja
    patch
    gcc
    git
)

missing_commands=()
for cmd in "${required_commands[@]}"; do
    if ! command -v "$cmd" >/dev/null 2>&1; then
        missing_commands+=("$cmd")
    fi
done

if [[ "${#missing_commands[@]}" -ne 0 ]]; then
    echo "Missing required commands for installer build: ${missing_commands[*]}" >&2
    echo "Use a Windows Cygwin environment with WiX toolset in PATH (or WIX set)." >&2
    exit 1
fi

git submodule update --init sshfs

if [[ "$check_only" -eq 1 ]]; then
    echo "Installer prerequisites are satisfied."
    exit 0
fi

CC=gcc CXX=g++ make goal
