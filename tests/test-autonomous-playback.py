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


def main():
    global initial
    if len(sys.argv) != 2 or sys.argv[1] not in ("natural", "repeat"):
        raise SystemExit("Usage: test-autonomous-playback.py natural|repeat")
    initial = proc()
    print(initial, flush=True)
    if "MainPID=0" in initial:
        raise RuntimeError("Renderer has no running process")
    {"natural": natural, "repeat": repeat}[sys.argv[1]]()
    identity()
    print("PASS: autonomous playback suite; process and invocation unchanged", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, ValueError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        print("State left intact; inspect diagnostics before restarting.", file=sys.stderr)
        sys.exit(1)
