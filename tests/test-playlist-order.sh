#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -g -O1 -Wall -Wextra -Werror -pedantic \
    -fsanitize=undefined -fno-sanitize-recover=undefined \
    -I"$root/src" "$root/tests/test-playlist-order.c" \
    "$root/src/playlist-order.c" -o "$tmp/test-playlist-order"
"$tmp/test-playlist-order"
