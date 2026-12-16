#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -eq 1 ]] || die "Usage: scripts/build.sh VERSION"
version="$1"; version_ok "$version"
jobs="${BUILD_JOBS:-2}"
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || die "BUILD_JOBS must be a positive integer"
for cmd in git tar make pkg-config dpkg-buildflags sha256sum python3; do require "$cmd"; done
[[ -z "$(git -C "$ROOT" status --porcelain)" ]] || die "Commit or stash changes before building"
pkg-config --exists glib-2.0 gthread-2.0 gstreamer-1.0 libupnp || die "Missing development libraries"
commit="$(git -C "$ROOT" rev-parse HEAD)"
mkdir -p "$ROOT/build"
out="$ROOT/build/$version"
mkdir "$out" || die "Build directory already exists; preserve or move it first"
mkdir "$out/source"
git -C "$ROOT" archive "$commit" | tar -x -C "$out/source"
(
    cd "$out/source"
    # Do not let upstream git describe discover the enclosing checkout.
    export GIT_CEILING_DIRECTORIES="$out"
    export DEB_BUILD_MAINT_OPTIONS=hardening=+all
    export CFLAGS="$(dpkg-buildflags --get CFLAGS)"
    export CPPFLAGS="$(dpkg-buildflags --get CPPFLAGS)"
    export LDFLAGS="$(dpkg-buildflags --get LDFLAGS)"
    ./autogen.sh
    ./configure --prefix=/usr --disable-dependency-tracking
    grep -Eq '^#define HAVE_GST([[:space:]]|$)' config.h || die "GStreamer not enabled"
    grep -Eq '^#define HAVE_LIBUPNP([[:space:]]|$)' config.h || die "libupnp not enabled"
    make -j"$jobs"
    make check
    bash tests/test-last-change.sh
    bash tests/test-playlist-order.sh
    bash tests/test-song-metadata.sh
    python3 -m compileall -q tests
    # Execute module-level definitions without calling the live test or using the network.
    env RENDERER_URL=http://127.0.0.1:9 \
        MEDIA_URL_A=http://example.invalid/a.mp4 \
        MEDIA_URL_B=http://example.invalid/b.mp4 \
        MEDIA_URL_C=http://example.invalid/c.mp4 \
        python3 -c 'import runpy; import http.server; m = runpy.run_path("tests/test-playlist-reporting.py"); assert issubclass(m["Callback"], http.server.BaseHTTPRequestHandler); assert callable(m["http_request"]); print("PASS: playlist test import and callback definitions"); n = runpy.run_path("tests/test-current-media.py"); assert callable(n["run"]); print("PASS: current-media test import")'
    test -x src/gmediarender
    src/gmediarender --dump-transport-scpd > "$out/transport.xml"
    python3 - "$out/transport.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
names = {e.text for e in root.findall(".//{*}action/{*}name")}
required = {"Next", "Previous", "X_GetPlaylistPosition", "X_GetPlaylist", "X_GetPlaylistEntry", "X_GetPlaybackHistory", "X_GetCurrentMedia"}
if not required <= names:
    raise SystemExit("FAIL: missing expected navigation actions")
print("PASS: navigation and reporting SCPD")
mode = next((v for v in root.findall(".//{*}stateVariable")
             if v.findtext("{*}name") == "CurrentPlayMode"), None)
if mode is None or not {"NORMAL", "REPEAT_ONE", "REPEAT_ALL", "SHUFFLE", "RANDOM"} <= {v.text for v in mode.findall(".//{*}allowedValue")}:
    raise SystemExit("FAIL: missing playback mode")
print("PASS: five playback modes SCPD")
PY
) 2>&1 | tee "$out/build.log"
install -m0755 "$out/source/src/gmediarender" "$out/gmediarender"
(
    cd "$out"
    sha256sum gmediarender > SHA256SUMS
    printf 'version=%s\ncommit=%s\narchitecture=%s\n' "$version" "$commit" "$(uname -m)" > manifest.txt
    pkg-config --modversion glib-2.0 gstreamer-1.0 libupnp >> manifest.txt
    sha256sum -c SHA256SUMS
)
printf 'PASS: build candidate %s (%s); no installation or playback performed\n' "$version" "$commit"
