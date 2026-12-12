#!/usr/bin/env bash
# Build NASM as a static ELF64 payload for NwOS.
#
# Usage:
#   MUSL_GCC=/path/to/musl-gcc ./ports/nasm/build.sh
#
# The result is written to local/nasm/nasm, where the local package manager
# picks it up on the next `python3 tools/gen_packages.py` run. NASM is not
# linked into the NwOS kernel; the kernel only provides the generic ELF64
# loader and Linux-compatible syscall layer.
set -Eeuo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
ROOT="$(cd -- "$HERE/../.." && pwd -P)"
SOURCE="$HERE/nasm"
BUILD="$HERE/build-musl"
ARTIFACT="$ROOT/local/nasm/nasm"
MUSL_GCC="${MUSL_GCC:-/tmp/musl/musl-gcc}"

say() { printf '[nasm-port] %s\n' "$*"; }
die() { printf '[nasm-port] error: %s\n' "$*" >&2; exit 1; }

[ -f "$SOURCE/configure" ] || die "missing $SOURCE/configure"
[ -x "$MUSL_GCC" ] || die "musl-gcc not found at $MUSL_GCC (set MUSL_GCC)"
[ -f "$SOURCE/LICENSE" ] || die "missing NASM license"

rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"

say "configuring static NASM build"
CC="$MUSL_GCC" "$SOURCE/configure" \
    --prefix=/usr \
    CFLAGS="-O2 -fno-pie" \
    LDFLAGS="-static -no-pie" >/dev/null

say "building nasm"
make -j"$(nproc)" nasm >/dev/null

[ -x "$BUILD/nasm" ] || die "build did not produce nasm"

mkdir -p "$(dirname -- "$ARTIFACT")"
cp "$BUILD/nasm" "$ARTIFACT"
strip --strip-all "$ARTIFACT"

cp "$SOURCE/LICENSE" "$ROOT/local/nasm/LICENSE"

say "installed package payload: $ARTIFACT ($(stat -c '%s' "$ARTIFACT") bytes)"
say "license: local/nasm/LICENSE (BSD-2-Clause)"
say "next: python3 tools/gen_packages.py && make -j\$(nproc) && make iso"
