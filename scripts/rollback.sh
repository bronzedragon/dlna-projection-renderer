#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -ge 2 && $# -le 3 && "$2" == --execute ]] || die "Usage: scripts/rollback.sh DEPLOYED_VERSION --execute [--failed-service]"
[[ $# -eq 2 || "$3" == --failed-service ]] || die "Unknown option"
version="$1"; version_ok "$version"
lock_lifecycle
: "${RENDERER_URL:?Set RENDERER_URL to the local renderer HTTP base URL}"
backup="$CONF.before-$version.bak"
[[ -f "$backup" ]] || die "No matching deployment backup"
[[ "$(configured_version "$CONF")" == "$version" ]] || die "Configured version differs from rollback request"
old="$(configured_version "$backup")"; version_ok "$old"
[[ "$old" != "$version" && -x "$BIN_DIR/gmediarender-$old" ]] || die "Rollback binary unavailable"
# Refuse to discard configuration edits made since deployment.
python3 - "$backup" "$CONF" "$old" "$version" <<'PY'
import re, sys
from pathlib import Path
backup, current, old, new = sys.argv[1:]
expected, count = re.subn(
    r"(?m)^ExecStart=/opt/projection-renderer/bin/gmediarender-" + re.escape(old) + r"(?=\s|$)",
    "ExecStart=/opt/projection-renderer/bin/gmediarender-" + new,
    Path(backup).read_text())
if count != 1 or expected != Path(current).read_text():
    raise SystemExit("FAIL: configuration changed since deployment; review and restore manually")
PY
if systemctl is-active --quiet "$SERVICE"; then
    [[ $# -eq 2 ]] || die "Do not use --failed-service on an active renderer"
    require_idle
else
    [[ $# -eq 3 ]] || die "Inactive service; capture diagnostics first, then explicitly use --failed-service"
    [[ "$(systemctl show "$SERVICE" -p MainPID --value)" == 0 ]] || die "Service still has a process"
fi
printf 'Restore %s from %s\n' "$old" "$backup"
sudo -v
sudo cp -a "$backup" "$CONF"
sudo systemctl daemon-reload
sudo systemd-analyze verify /etc/systemd/system/projection-renderer.service
sudo systemctl restart "$SERVICE"
systemctl is-active --quiet "$SERVICE"
wait_ready "$BIN_DIR/gmediarender-$old"
printf 'PASS: rolled back to %s; prior binaries and backups retained\n' "$old"
