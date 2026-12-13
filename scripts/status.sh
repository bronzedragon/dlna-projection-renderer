#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
[[ $# -eq 0 ]] || die "Usage: scripts/status.sh"
printf 'Architecture: %s\n' "$(uname -m)"
printf 'Configured version: %s\n' "$(configured_version "$CONF")"
systemctl show "$SERVICE" -p ActiveState -p SubState -p MainPID -p NRestarts -p Restart
if systemctl is-active --quiet "$SERVICE"; then
    printf 'Running executable: %s\n' "$(basename "$(running_exe)")"
else
    die "Renderer service not active"
fi
