#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
flags=(-std=gnu11 -g -O1 -Wall -Wextra)
if [[ $# -eq 0 ]]; then
    flags+=(-fsanitize=undefined -fno-sanitize-recover=undefined)
elif [[ $# -eq 1 && "$1" == --memcheck ]]; then
    flags+=(-O0)
else
    echo "Usage: tests/test-song-metadata.sh [--memcheck]" >&2
    exit 2
fi
cc "${flags[@]}" $(pkg-config --cflags libupnp) -I"$root/src" \
    "$root/tests/test-song-metadata.c" "$root/src/song-meta-data.c" \
    "$root/src/xmldoc.c" "$root/src/xmlescape.c" \
    $(pkg-config --libs libupnp) -o "$tmp/test-song-metadata"
if [[ $# -eq 1 ]]; then
    valgrind --tool=memcheck --leak-check=full --track-origins=yes \
        --error-exitcode=99 "$tmp/test-song-metadata"
else
    "$tmp/test-song-metadata"
fi
