#!/usr/bin/env python3
"""Authorized full-length bench playback regression; no seeks or forced EOS."""
import os
import runpy
import sys
import time
from pathlib import Path

# Reuse the already accepted SOAP, metadata, state and process checks.
nav = runpy.run_path(str(Path(__file__).with_name("test-v0.4.2-navigation.py")))
A, B, C = (nav[k] for k in ("A", "B", "C"))
soap, fields, check, meta, proc = (nav[k] for k in ("soap", "fields", "check", "meta", "proc"))
playing = ["PAUSE", "STOP", "SEEK"]
limit = int(os.environ.get("EOS_TIMEOUT_SECONDS", "1200"))
if not 30 <= limit <= 7200:
    raise SystemExit("EOS_TIMEOUT_SECONDS must be between 30 and 7200")
initial = None


def identity():
    if proc() != initial:
        raise RuntimeError("Service process or invocation changed")


def seconds(value):
    try:
        h, m, s = map(int, value.split(":"))
        return h * 3600 + m * 60 + s
    except (ValueError, AttributeError):
        return 0


def idle(label):
    identity()
    check(label, "", 0, 0, 0, "NO_MEDIA_PRESENT", [])
    identity()


def load(mode, standard=False):
    idle("Start unloaded")
    soap("SetPlayMode", NewPlayMode=mode)
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    soap("X_AppendPlaylistURI", NextURI=C, NextURIMetaData=meta(C))
    if standard:
        soap("SetNextAVTransportURI", NextURI=B, NextURIMetaData=meta(B))
    soap("Play", Speed=1)


def wait_end(uri, target, label, repeat=False):
    """Require evidence of near-end playback before accepting a transition."""
    deadline = time.monotonic() + limit
    high = 0
    duration = 0
    seen = False
    while time.monotonic() < deadline:
        identity()
        p = fields("GetPositionInfo")
        current = p.get("TrackURI", "")
        pos = seconds(p.get("RelTime", ""))
        d = seconds(p.get("TrackDuration", ""))
        near = duration > 20 and high >= duration - 8
        if current != uri:
            if not repeat and current == target and seen and near:
                identity()
                print("PASS:", label, flush=True)
                return
            raise RuntimeError(label + ": unexpected or premature URI transition")
        if repeat and seen and near and pos <= 5 and high - pos >= 15:
            # Position reset can precede the actual decoder restart; require
            # subsequent time advancement without changing media.
            while time.monotonic() < deadline:
                identity()
                q = fields("GetPositionInfo")
                if q.get("TrackURI") != uri:
                    raise RuntimeError(label + ": repeat changed URI")
                if 2 <= seconds(q.get("RelTime", "")) <= 15:
                    print("PASS:", label, flush=True)
                    return
                time.sleep(1)
            break
        if d > 20:
            seen = True
            duration = max(duration, d)
            high = max(high, pos)
        time.sleep(1)
    raise RuntimeError(label + ": timed out awaiting observed end-of-stream")


def natural():
    load("NORMAL", standard=True)
    wait_end(A, B, "Natural EOS A -> standard next B")
    check("Standard next consumed and inserted", B, 2, 3, 1, "PLAYING",
          playing + ["NEXT", "PREVIOUS"])
    wait_end(B, C, "Natural EOS B -> internal next C")
    check("Internal next selected", C, 3, 3, 0, "PLAYING",
          playing + ["PREVIOUS"])
    wait_end(C, "", "Natural terminal EOS C")
    idle("Terminal EOS clears all media and playlist state")


def repeat():
    load("REPEAT_ONE")
    for n in range(1, 3):
        wait_end(A, A, f"Natural repeat-one cycle {n}", repeat=True)
        check("Repeat retains pending entry and selection", A, 1, 2, 1,
              "PLAYING", playing + ["NEXT"])
        if fields("GetTransportSettings").get("PlayMode") != "REPEAT_ONE":
            raise RuntimeError("Repeat mode changed unexpectedly")
    soap("SetPlayMode", NewPlayMode="NORMAL")
    wait_end(A, C, "Normal mode resumes pending advancement")
    check("Pending item selected after repeat", C, 2, 2, 0,
          "PLAYING", playing + ["PREVIOUS"])
    wait_end(C, "", "Natural terminal EOS after repeat")
    idle("Repeat suite leaves renderer unloaded")


def current():
    return fields("X_GetCurrentMedia")


def require(condition, label):
    if not condition:
        raise RuntimeError(label)


def repeat_all():
    idle("Start unloaded")
    soap("SetPlayMode", NewPlayMode="REPEAT_ALL")
    require(fields("GetTransportSettings")["PlayMode"] == "REPEAT_ALL", "Mode not accepted")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    check("Single entry manual boundary", A, 1, 1, 0, "STOPPED", ["PLAY"])
    soap("Next", expected_error=701)
    soap("Previous", expected_error=701)
    soap("X_AppendPlaylistURI", NextURI=C, NextURIMetaData=meta(C))
    soap("SetNextAVTransportURI", NextURI=B, NextURIMetaData=meta(B))
    before = current()
    soap("Previous")
    check("Previous wraps first to last", C, 2, 2, 0, "STOPPED", ["PLAY", "NEXT", "PREVIOUS"], B)
    # Standard slot has priority over wrap even when current is the last item.
    soap("Next")
    check("Standard slot inserted after last", B, 3, 3, 0, "STOPPED", ["PLAY", "NEXT", "PREVIOUS"])
    soap("Next")
    check("Next wraps last to first", A, 1, 3, 2, "STOPPED", ["PLAY", "NEXT", "PREVIOUS"])
    require(int(current()["PlaylistRevision"]) == int(before["PlaylistRevision"])+3,
            "Manual wrap revision count")
    # Rebuild the intended A / B / C sequence for autonomous arbitration.
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    soap("X_AppendPlaylistURI", NextURI=C, NextURIMetaData=meta(C))
    soap("SetNextAVTransportURI", NextURI=B, NextURIMetaData=meta(B))
    soap("Play", Speed=1)
    actions = playing + ["NEXT", "PREVIOUS"]
    wait_end(A, B, "Repeat-all standard slot A -> B")
    check("Slot inserted once", B, 2, 3, 1, "PLAYING", actions)
    wait_end(B, C, "Repeat-all internal B -> C")
    check("Last item retains collection", C, 3, 3, 0, "PLAYING", actions)
    before = current()
    wait_end(C, A, "Repeat-all autonomous wrap C -> A")
    check("Wrap restores first entry", A, 1, 3, 2, "PLAYING", actions)
    after = current()
    require(int(after["PlaylistRevision"]) == int(before["PlaylistRevision"])+1,
            "Autonomous wrap revision")
    require(int(after["StateRevision"]) > int(before["StateRevision"]), "Wrap state revision")
    soap("Stop")
    check("Stop retains repeat-all collection", A, 1, 3, 2, "STOPPED", ["PLAY", "NEXT", "PREVIOUS"])
    soap("Previous")
    check("Stopped Previous wraps to last", C, 3, 3, 0, "STOPPED", ["PLAY", "NEXT", "PREVIOUS"])
    before = current()
    soap("SetPlayMode", NewPlayMode="NORMAL")
    check("NORMAL restores final boundary", C, 3, 3, 0, "STOPPED", ["PLAY", "PREVIOUS"])
    require(current()["PlaylistRevision"] == before["PlaylistRevision"], "Mode changed playlist revision")
    soap("Next", expected_error=701)
    soap("Play", Speed=1)
    wait_end(C, "", "NORMAL terminal EOS after repeat-all")
    idle("Multi-entry loop unloaded")
    soap("SetPlayMode", NewPlayMode="REPEAT_ALL")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    soap("Play", Speed=1)
    before = current()
    wait_end(A, A, "Single-entry repeat-all restart", repeat=True)
    check("Single entry retained", A, 1, 1, 0, "PLAYING", playing)
    after = current()
    require(after["PlaylistRevision"] == before["PlaylistRevision"], "Single repeat mutated playlist")
    require(int(after["StateRevision"]) > int(before["StateRevision"]), "Single repeat state revision")
    soap("SetPlayMode", NewPlayMode="NORMAL")
    wait_end(A, "", "Single-entry NORMAL terminal EOS")
    idle("Repeat-all suite leaves renderer unloaded")


def main():
    global initial
    if len(sys.argv) != 2 or sys.argv[1] not in ("natural", "repeat", "repeat-all"):
        raise SystemExit("Usage: test-autonomous-playback.py natural|repeat|repeat-all")
    initial = proc()
    print(initial, flush=True)
    if "MainPID=0" in initial:
        raise RuntimeError("Renderer has no running process")
    {"natural": natural, "repeat": repeat, "repeat-all": repeat_all}[sys.argv[1]]()
    identity()
    print("PASS: autonomous playback suite; process and invocation unchanged", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, ValueError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        print("State left intact; inspect diagnostics before restarting.", file=sys.stderr)
        sys.exit(1)
