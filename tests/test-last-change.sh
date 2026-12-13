#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
# Use the real collector, XML builder and escaping; stub only notification.
# Undefined-behavior sanitizer detects regressions in shift/index operations.
cc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=undefined \
    $(pkg-config --cflags libupnp) -I"$root/src" \
    "$root/tests/test-last-change.c" "$root/src/variable-container.c" \
    "$root/src/xmldoc.c" "$root/src/xmlescape.c" \
    $(pkg-config --libs libupnp) -o "$tmp/test-last-change"
"$tmp/test-last-change"
