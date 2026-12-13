#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -eq 2 && "$2" == --execute ]] || die "Usage: scripts/deploy.sh VERSION --execute (idle bench only)"
version="$1"; version_ok "$version"
lock_lifecycle
require_idle
out="$ROOT/build/$version"
[[ -f "$out/manifest.txt" && -x "$out/gmediarender" ]] || die "Build candidate first"
grep -Fxq "version=$version" "$out/manifest.txt" || die "Manifest version mismatch"
grep -Fxq "architecture=$(uname -m)" "$out/manifest.txt" || die "Architecture mismatch"
grep -Fxq "commit=$(git -C "$ROOT" rev-parse HEAD)" "$out/manifest.txt" || die "Candidate is not from current HEAD"
( cd "$out"; sha256sum -c SHA256SUMS )
old="$(configured_version "$CONF")"; version_ok "$old"
[[ "$old" != "$version" ]] || die "Version already configured"
[[ "$(running_exe)" == "$BIN_DIR/gmediarender-$old" ]] || die "Running executable differs from configured version"
[[ -x "$BIN_DIR/gmediarender-$old" ]] || die "Rollback executable missing"
target="$BIN_DIR/gmediarender-$version"
backup="$CONF.before-$version.bak"
tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT
python3 - "$CONF" "$tmp" "$old" "$version" <<'PY'
from pathlib import Path
import re, sys
source, target, old, new = sys.argv[1:]
data = Path(source).read_text()
pattern = r"(?m)^ExecStart=/opt/projection-renderer/bin/gmediarender-" + re.escape(old) + r"(?=\s|$)"
data, n = re.subn(pattern, "ExecStart=/opt/projection-renderer/bin/gmediarender-" + new, data)
if n != 1:
    raise SystemExit("FAIL: expected one executable substitution")
Path(target).write_text(data)
PY
printf 'Deploy %s over %s; backup: %s\n' "$version" "$old" "$backup"
sudo -v
sudo test ! -e "$target" || die "Versioned binary already exists"
sudo test ! -e "$backup" || die "Backup already exists"
require_idle
sudo install -d -m0755 "$BIN_DIR"
sudo install -o root -g root -m0755 "$out/gmediarender" "$target"
sudo cmp "$out/gmediarender" "$target"
sudo cp -a "$CONF" "$backup"
sudo install -o root -g root -m0644 "$tmp" "$CONF"
sudo systemctl daemon-reload
if ! sudo systemd-analyze verify /etc/systemd/system/projection-renderer.service; then
    sudo cp -a "$backup" "$CONF"
    sudo systemctl daemon-reload
    die "Unit verification failed; original config restored; service not restarted"
fi
printf 'Restarting renderer. On failure retain diagnostics; rollback: scripts/rollback.sh %s --execute\n' "$version"
sudo systemctl restart "$SERVICE"
systemctl is-active --quiet "$SERVICE" || die "Service not active; inspect before rollback"
[[ "$(running_exe)" == "$target" ]] || die "Unexpected running executable; inspect before rollback"
printf 'PASS: deployed %s; hardware acceptance remains pending\n' "$version"
