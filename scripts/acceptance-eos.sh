#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -eq 2 && "$2" == --execute && ( "$1" == natural || "$1" == repeat || "$1" == repeat-all || "$1" == shuffle || "$1" == random ) ]] ||
    die "Usage: scripts/acceptance-eos.sh natural|repeat|repeat-all|shuffle|random --execute (authorized idle bench only)"
lock_lifecycle
: "${MEDIA_URL_A:?Set MEDIA_URL_A}" "${MEDIA_URL_B:?Set MEDIA_URL_B}" "${MEDIA_URL_C:?Set MEDIA_URL_C}"
require_idle
media_preflight
require_idle
cd "$ROOT"
export RENDERER_SERVICE="$SERVICE"
python3 tests/test-autonomous-playback.py "$1"
printf 'PASS: autonomous playback protocol checks; confirm actual EOS in local journal and visual output separately\n'
