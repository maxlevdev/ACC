#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR"
ctest --test-dir "$BUILD_DIR" --output-on-failure

for target in "$PREFIX/bin/acc" "$PREFIX/bin/a++"; do
  if [[ -e "$target" || -L "$target" ]]; then
    if [[ "${ACC_FORCE_INSTALL:-0}" != "1" ]]; then
      printf 'Refusing to overwrite existing command: %s\n' "$target" >&2
      printf 'Set ACC_FORCE_INSTALL=1 only after checking the existing file.\n' >&2
      exit 1
    fi
    mv "$target" "$target.backup.$(date +%Y%m%d-%H%M%S)"
  fi
done

install -Dm755 "$BUILD_DIR/acc" "$PREFIX/bin/acc"
ln -s "$PREFIX/bin/acc" "$PREFIX/bin/a++"
printf 'Installed ACC to %s/bin/acc and %s/bin/a++\n' "$PREFIX" "$PREFIX"
