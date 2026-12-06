#!/bin/bash

set -euo pipefail

module="${1:-./main}"
wasm_dis="${WASM_DIS:-wasm-dis}"
expected='(import "oliphaunt_postmaster_v1" "fd_sync_range" (func $__imported_oliphaunt_postmaster_v1_fd_sync_range (param i32 i64 i64 i32) (result i32)))'

command -v "$wasm_dis" >/dev/null 2>&1 || {
    echo "missing wasm disassembler: $wasm_dis" >&2
    exit 2
}
[ -f "$module" ] || {
    echo "missing Wasm module: $module" >&2
    exit 2
}

"$wasm_dis" "$module" -o - | grep -F "$expected" >/dev/null || {
    echo "fd_sync_range import does not match the versioned ABI" >&2
    exit 1
}

if "$wasm_dis" "$module" -o - |
    grep -F '(import "wasix_32v1" "fd_sync_range"' >/dev/null; then
    echo "fd_sync_range must not be aliased into wasix_32v1" >&2
    exit 1
fi

echo "c_sync_file_range import signature passed"
