#!/usr/bin/env bash
# Shared bench lifecycle helpers. Source from Bash only.
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "$BASH_SOURCE")/.." && pwd -P)"
SERVICE=projection-renderer.service
CONF=/etc/systemd/system/projection-renderer.service.d/99-mime.conf
BIN_DIR=/opt/projection-renderer/bin

die() { printf 'FAIL: %s\n' "$*" >&2; exit 1; }
version_ok() { [[ "$1" =~ ^v[0-9]+\.[0-9]+\.[0-9]+[a-z]?$ ]] || die "Invalid version: $1"; }
as_operator() { (( EUID != 0 )) || die "Run as the normal operator; sudo is used only for installation."; }
require() { command -v "$1" >/dev/null || die "Missing command: $1"; }

running_exe() {
    local pid
    pid="$(systemctl show "$SERVICE" -p MainPID --value)"
    [[ "$pid" =~ ^[1-9][0-9]*$ ]] || die "No running renderer PID"
    readlink -f "/proc/$pid/exe"
}

# Enforce a local target and check transport state without printing private URI data.
require_idle() {
    : "${RENDERER_URL:?Set RENDERER_URL to the local renderer HTTP base URL}"
    python3 - "$RENDERER_URL" <<'PY'
import ipaddress, json, socket, subprocess, sys, urllib.parse
u = urllib.parse.urlsplit(sys.argv[1])
if u.scheme != "http" or not u.hostname or not u.port or u.username or u.password or u.query or u.fragment or u.path not in ("", "/"):
    raise SystemExit("FAIL: RENDERER_URL must be a local HTTP base URL with port")
local = {ipaddress.ip_address(a["local"]) for dev in json.loads(subprocess.check_output(["ip","-j","address","show"])) for a in dev.get("addr_info", [])}
resolved = {ipaddress.ip_address(a[4][0]) for a in socket.getaddrinfo(u.hostname, u.port, type=socket.SOCK_STREAM)}
if not resolved or not resolved <= local:
    raise SystemExit("FAIL: renderer URL must resolve to this machine")
PY
    local state
    state="$(python3 "$ROOT/tests/avtransport.py" GetTransportInfo)"
    grep -Fxq '  CurrentTransportState: NO_MEDIA_PRESENT' <<<"$state" ||
        die "Renderer must be unloaded and idle"
    grep -Fxq '  CurrentTransportStatus: OK' <<<"$state" ||
        die "Renderer transport status is not OK"
}

# Parse only the single known ExecStart form; never source the service environment.
configured_version() {
    python3 - "$1" <<'PY'
import re, sys
from pathlib import Path
lines = [l for l in Path(sys.argv[1]).read_text().splitlines() if l.startswith("ExecStart=") and l != "ExecStart="]
if len(lines) != 1:
    raise SystemExit("FAIL: expected exactly one nonempty ExecStart")
m = re.match(r"ExecStart=/opt/projection-renderer/bin/gmediarender-(v[0-9]+\.[0-9]+\.[0-9]+[a-z]?)(?=\s|$)", lines[0])
if not m:
    raise SystemExit("FAIL: unsupported ExecStart format")
print(m.group(1))
PY
}

# Serialize operator lifecycle commands from this checkout. Other automation must be disabled.
lock_lifecycle() {
    mkdir -p "$ROOT/local"
    exec 9>"$ROOT/local/lifecycle.lock"
    flock -n 9 || die "Another lifecycle command is running"
}

# Verify stable service identity and multiple successful idle SOAP responses.
# Preserve a failed process's diagnostics; do not restart it here.
wait_ready() {
    local expected="$1" identity snapshot reply good=0
    identity="$(systemctl show "$SERVICE" -p MainPID -p InvocationID -p NRestarts)"
    [[ "$(running_exe)" == "$expected" ]] || die "Unexpected startup executable"
    for ((attempt=1; attempt<=10; attempt++)); do
        systemctl is-active --quiet "$SERVICE" || die "Service terminated during readiness verification"
        snapshot="$(systemctl show "$SERVICE" -p MainPID -p InvocationID -p NRestarts)"
        [[ "$snapshot" == "$identity" ]] || die "Service identity changed during startup"
        if reply="$(timeout 4s python3 "$ROOT/tests/avtransport.py" GetTransportInfo 2>/dev/null)" &&
           grep -Fxq '  CurrentTransportState: NO_MEDIA_PRESENT' <<<"$reply" &&
           grep -Fxq '  CurrentTransportStatus: OK' <<<"$reply"; then
            good=$((good + 1))
        else
            good=0
        fi
        if (( good >= 5 )); then
            systemctl is-active --quiet "$SERVICE" || die "Service terminated during readiness verification"
            [[ "$(systemctl show "$SERVICE" -p MainPID -p InvocationID -p NRestarts)" == "$identity" ]] ||
                die "Service identity changed during readiness verification"
            [[ "$(running_exe)" == "$expected" ]] || die "Unexpected running executable"
            printf 'PASS: stable service identity and five consecutive idle SOAP probes\n'
            return 0
        fi
        sleep 2
    done
    die "Readiness verification timed out; inspect service and core diagnostics"
}

# Bench-only media readiness. No renderer mutation or redirect following.
media_preflight() {
    local enabled="${MEDIA_PREFLIGHT_ENABLED:-true}"
    case "$enabled" in
        false|0) printf 'SKIP: media readiness preflight disabled\n'; return 0 ;;
        true|1) ;;
        *) die "MEDIA_PREFLIGHT_ENABLED must be true or false" ;;
    esac
    require curl
    local timeout="${MEDIA_PREFLIGHT_TIMEOUT:-60}"
    local bytes="${MEDIA_PREFLIGHT_BYTES:-65536}"
    local retries="${MEDIA_PREFLIGHT_RETRIES:-2}"
    [[ "$timeout" =~ ^[1-9][0-9]{0,2}$ ]] && (( timeout <= 300 )) ||
        die "MEDIA_PREFLIGHT_TIMEOUT must be 1-300 seconds"
    [[ "$bytes" =~ ^[1-9][0-9]{0,6}$ ]] && (( bytes <= 1048576 )) ||
        die "MEDIA_PREFLIGHT_BYTES must be 1-1048576"
    [[ "$retries" =~ ^[0-5]$ ]] || die "MEDIA_PREFLIGHT_RETRIES must be 0-5"
    local label key uri result status received elapsed attempt ok
    for label in A B C; do
        key="MEDIA_URL_$label"
        uri="${!key}"
        [[ "$uri" == http://* || "$uri" == https://* ]] ||
            die "Fixture $label must be HTTP(S)"
        ok=0
        for ((attempt=1; attempt<=retries+1; attempt++)); do
            if result="$(curl --disable --silent --fail \
                --proto '=http,https' \
                --connect-timeout 5 --max-time "$timeout" \
                --range "0-$((bytes-1))" --max-filesize "$bytes" \
                --output /dev/null \
                --write-out '%{http_code} %{size_download} %{time_total}' \
                --url "$uri" 2>/dev/null)"; then
                read -r status received elapsed <<<"$result"
                if [[ "$status" == 206 && "$received" == "$bytes" ]]; then
                    printf 'PASS: media fixture %s: HTTP %s, %s bytes, %ss (attempt %s)\n' \
                        "$label" "$status" "$received" "$elapsed" "$attempt"
                    ok=1
                    break
                fi
            fi
            printf 'WARN: media fixture %s readiness attempt %s failed\n' "$label" "$attempt" >&2
            if (( attempt <= retries )); then sleep 2; fi
        done
        (( ok )) || die "Media fixture $label unavailable; no playback test started"
    done
    printf 'PASS: media readiness preflight\n'
}
