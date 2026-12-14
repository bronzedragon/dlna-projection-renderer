#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -eq 1 && "$1" == --execute ]] || die "Usage: scripts/acceptance.sh --execute (authorized idle bench only)"
lock_lifecycle
: "${MEDIA_URL_A:?Set MEDIA_URL_A}" "${MEDIA_URL_B:?Set MEDIA_URL_B}" "${MEDIA_URL_C:?Set MEDIA_URL_C}"
require_idle
media_preflight
require_idle
cd "$ROOT"
export RENDERER_SERVICE="$SERVICE"
python3 tests/test-v0.4.2-navigation.py
printf 'PASS: manual navigation suite; natural EOS, race and physical acceptance remain separate\n'
