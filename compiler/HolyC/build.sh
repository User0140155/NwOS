#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"
ROOT="$PWD"
OUT="$ROOT/builded"
mkdir -p "$OUT"

if ! command -v clang >/dev/null 2>&1; then
  echo "[HolyC] ERROR: clang not found"
  exit 1
fi

echo "[HolyC] Building host compiler..."
clang -std=c11 -O2 -Wall -Wextra -I"$ROOT" \
  "$ROOT/main.c" "$ROOT/holyc.c" "$ROOT/hcpp.c" \
  -fuse-ld=lld \
  -o "$OUT/holyc"

cp "$OUT/holyc" "$ROOT/holyc"
chmod +x "$ROOT/holyc"

echo "[HolyC] OK: $OUT/holyc"
echo "[HolyC] OK: $ROOT/holyc"
