#!/usr/bin/env bash
set -euo pipefail

# Shared libraries loaded from third-party processes must only depend on the
# base system libraries, not extra runtime libraries. ld-linux-x86-64.so.2 is
# the glibc dynamic loader and also provides __tls_get_addr.
allowed="libc.so.6 libm.so.6 libpthread.so.0 ld-linux-x86-64.so.2"
status=0

if [ "$#" -lt 1 ]; then
  echo "usage: $0 <shared-library>..." >&2
  exit 2
fi

for library in "$@"; do
  if [ ! -f "$library" ]; then
    echo "missing shared library: $library" >&2
    exit 1
  fi
  needed="$(readelf -d "$library" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p' | sort -u)"
  printf '%s: NEEDED %s\n' "$library" "$(printf '%s' "$needed" | tr '\n' ' ')"
  for item in $needed; do
    case " $allowed " in
      *" $item "*) ;;
      *)
        echo "ERROR: $library needs disallowed runtime dependency: $item" >&2
        status=1
        ;;
    esac
  done
done

exit "$status"
