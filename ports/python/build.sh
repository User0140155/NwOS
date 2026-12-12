#!/usr/bin/env bash
# Build the installable NwOS Python runtime.
#
# Usage:
#   MUSL_GCC=/path/to/musl-gcc ./ports/python/build.sh
#
# The runtime is a static ELF64 program. It is shipped through the local
# package repository (local/python) and is not part of the NwOS kernel.
set -Eeuo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
ROOT="$(cd -- "$HERE/../.." && pwd -P)"
RUNTIME="$HERE/nwos/runtime"
BUILD="$HERE/build"
ARTIFACT="$ROOT/local/python/python"
MUSL_GCC="${MUSL_GCC:-/tmp/musl/musl-gcc}"

say() { printf '[python-port] %s\n' "$*"; }
die() { printf '[python-port] error: %s\n' "$*" >&2; exit 1; }

[ -x "$MUSL_GCC" ] || die "musl-gcc not found at $MUSL_GCC (set MUSL_GCC)"
[ -f "$RUNTIME/python_runtime.c" ] || die "missing runtime sources"
[ -f "$HERE/cpython/LICENSE" ] || die "missing CPython license reference"

rm -rf "$BUILD"
mkdir -p "$BUILD"
mkdir -p "$(dirname -- "$ARTIFACT")"

say "compiling static Python subset runtime"
"$MUSL_GCC" -static -O2 -fno-pie -no-pie \
    -I "$HERE/nwos" -I "$RUNTIME" \
    "$HERE/nwos/main.c" \
    "$HERE/nwos/shim.c" \
    "$RUNTIME/python_runtime.c" \
    "$RUNTIME/python_parse.c" \
    "$RUNTIME/python_eval.c" \
    "$RUNTIME/python_builtins.c" \
    "$RUNTIME/python_methods.c" \
    -o "$BUILD/python"

[ -x "$BUILD/python" ] || die "build did not produce python"

cp "$BUILD/python" "$ARTIFACT"
strip --strip-all "$ARTIFACT"
cp "$HERE/cpython/LICENSE" "$ROOT/local/python/PYTHON-LICENSE"

say "installed package payload: $ARTIFACT ($(stat -c '%s' "$ARTIFACT") bytes)"
say "next: python3 tools/gen_packages.py && make -j\$(nproc) && make iso"
