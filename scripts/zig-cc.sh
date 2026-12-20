#!/usr/bin/env bash
# CMake compiler wrapper: build with Zig's bundled clang for a glibc baseline.
#
# Environment:
#   ZIG_BIN    path to the zig executable (optional; auto-detected: `zig` on
#              PATH, then the ziglang Python package installed by pip)
#   ZIG_TARGET target triple (default: x86_64-linux-gnu.2.17)
set -euo pipefail

zig="${ZIG_BIN:-}"
if [ -z "$zig" ]; then
  if command -v zig >/dev/null 2>&1; then
    zig="zig"
  elif python3 -c 'import ziglang' >/dev/null 2>&1; then
    zig="$(python3 -c 'import os, ziglang; print(os.path.join(os.path.dirname(ziglang.__file__), "zig"))')"
  else
    echo "zig-cc: set ZIG_BIN or install the ziglang Python package" >&2
    exit 1
  fi
fi

exec "$zig" cc -target "${ZIG_TARGET:-x86_64-linux-gnu.2.17}" "$@"
