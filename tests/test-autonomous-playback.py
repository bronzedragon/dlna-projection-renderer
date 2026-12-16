#!/usr/bin/env python3
"""Authorized full-length bench playback regression; no seeks or forced EOS."""
import os
import runpy
import sys
import time
import xml.etree.ElementTree as ET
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
    targets = (target,) if isinstance(target, str) else tuple(target)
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
            if not repeat and current in targets and seen and near:
                identity()
                print("PASS:", label, flush=True)
                return current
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


def shuffled_snapshot():
    report = fields("X_GetPlaylist")
    doc = ET.fromstring(report["Playlist"])
    rows = [(int(e.attrib["id"]), int(e.attrib["originalIndex"]),
             e.findtext("URI"), e.findtext("URIMetaData")) for e in doc.findall("Entry")]
    require(len({r[0] for r in rows}) == len(rows), "Duplicate entry identity")
    require(sorted(r[1] for r in rows) == list(range(1, len(rows)+1)),
            "Canonical indices are not a permutation")
    for index, row in enumerate(rows, 1):
        entry = {k: v.strip() for k, v in soap("X_GetPlaylistEntry", Index=index).items()}
        require(entry["URI"] == row[2] and entry["URIMetaData"] == row[3],
                "Indexed payload differs from snapshot")
    return rows


def finite_shuffle():
    idle("Start unloaded")
    soap("SetPlayMode", NewPlayMode="NORMAL")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    duplicate = meta(A).replace("Navigation test A", "Duplicate A")
    for uri, payload in ((B, meta(B)), (A, duplicate), (C, meta(C))):
        soap("X_AppendPlaylistURI", NextURI=uri, NextURIMetaData=payload)
    original = shuffled_snapshot()
    before = current()
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    rows = shuffled_snapshot()
    require(rows[0] == original[0], "Mode change changed current")
    require(sorted(rows, key=lambda r:r[1]) == original, "Canonical payloads changed")
    after = current()
    require(int(after["PlaylistRevision"]) == int(before["PlaylistRevision"])+(rows != original),
            "Shuffle order revision mismatch")
    require(int(after["StateRevision"]) > int(before["StateRevision"]), "Mode state revision")
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    require(shuffled_snapshot() == rows and current()["PlaylistRevision"] == after["PlaylistRevision"],
            "No-op shuffle changed order or revision")
    soap("Next")
    require(current()["CurrentURIMetaData"] == rows[1][3], "Next lost entry metadata")
    soap("Previous")
    require(current()["CurrentURIMetaData"] == rows[0][3], "Previous lost metadata")
    soap("SetPlayMode", NewPlayMode="NORMAL")
    restored = shuffled_snapshot()
    require(restored[:2] == rows[:2] and restored[2:] == sorted(rows[2:], key=lambda r:r[1]),
            "Restore must preserve traversed prefix and canonical pending suffix")
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    require(shuffled_snapshot()[:2] == rows[:2], "Shuffle lost forward history")
    soap("Next")
    require(current()["CurrentURIMetaData"] == rows[1][3], "Next did not retrace")
    # Consume a standard slot after a potentially noncanonical selection.
    before_rows = shuffled_snapshot()
    soap("SetNextAVTransportURI", NextURI=C, NextURIMetaData=meta(C))
    soap("Next")
    inserted = shuffled_snapshot()
    require(inserted[2][0] not in {r[0] for r in before_rows}, "Slot reused entry identity")
    require(inserted[2][1] == before_rows[1][1]+1 and inserted[2][2:] == (C, meta(C)),
            "Slot canonical insertion/metadata")
    require([r[0] for r in inserted[:2]] == [r[0] for r in before_rows[:2]], "Slot changed prefix")
    soap("X_ClearPlaylist")
    retained = shuffled_snapshot()
    require([r[0] for r in retained] == [r[0] for r in inserted[:3]], "Clear removed retained IDs")
    require([r[2:] for r in retained] == [r[2:] for r in inserted[:3]], "Clear corrupted payloads")
    soap("Next", expected_error=701)
    soap("SetAVTransportURI", CurrentURI="", CurrentURIMetaData="")
    idle("Stopped shuffle, identity, history and slot tests complete")
    # Autonomous pass uses three distinct URIs; inspect selected permutation.
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    for uri in (B,C):
        soap("X_AppendPlaylistURI", NextURI=uri, NextURIMetaData=meta(uri))
    rows = shuffled_snapshot()
    require(rows[0][2] == A and {r[2] for r in rows} == {A,B,C}, "Invalid shuffle fixture")
    soap("Play", Speed=1)
    for index, row in enumerate(rows):
        target = rows[index+1][2] if index+1 < len(rows) else ""
        wait_end(row[2], target, f"Finite shuffle natural EOS {index+1}")
        if target:
            require(current()["CurrentURIMetaData"] == rows[index+1][3],
                    "Autonomous selection lost metadata")
    idle("Finite shuffle unloads at end")
    # A singleton must not repeat in finite SHUFFLE.
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    soap("Play", Speed=1)
    wait_end(A, "", "Single-entry finite shuffle EOS")
    idle("Single-entry shuffle unloaded")
    soap("SetPlayMode", NewPlayMode="NORMAL")


def random_playback():
    idle("Start unloaded")
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    for uri in (B, C):
        soap("X_AppendPlaylistURI", NextURI=uri, NextURIMetaData=meta(uri))
    rows = shuffled_snapshot()
    before = current()
    soap("SetPlayMode", NewPlayMode="RANDOM")
    after = current()
    require(after["PlayMode"] == "RANDOM" and
            after["PlaylistRevision"] == before["PlaylistRevision"] and
            int(after["StateRevision"]) > int(before["StateRevision"]) and
            shuffled_snapshot() == rows, "SHUFFLE to RANDOM must preserve permutation")
    soap("Previous", expected_error=701)
    for row in rows[1:]:
        soap("Next")
        require(current()["CurrentURIMetaData"] == row[3], "Stopped RANDOM order")
    before = current()
    require("NEXT" in before["Actions"].split(","), "RANDOM must advertise Next at boundary")
    for _ in range(3):
        require(shuffled_snapshot() == rows and current()["PlaylistRevision"] == before["PlaylistRevision"],
                "Boundary reporting changed permutation or revision")
        fields("GetCurrentTransportActions")
    soap("SetPlayMode", NewPlayMode="RANDOM")
    require(current()["StateRevision"] == before["StateRevision"], "No-op RANDOM changed state revision")
    # The independent slot wins at the cycle boundary, even for duplicate URI.
    slot_meta = meta(A).replace("Navigation test A", "Standard slot duplicate A")
    soap("SetNextAVTransportURI", NextURI=A, NextURIMetaData=slot_meta)
    before = current()
    soap("Next")
    extended = shuffled_snapshot()
    require(len(extended)==4 and extended[-1][2:] == (A,slot_meta) and
            extended[-1][0] not in {r[0] for r in rows}, "Slot priority or identity")
    require(current()["Position"]=="4" and not current()["NextURI"] and
            int(current()["PlaylistRevision"])==int(before["PlaylistRevision"])+1,
            "Slot selection state/revision")
    before = current()
    soap("Next")
    wrapped = shuffled_snapshot()
    require(set(wrapped)==set(extended) and wrapped[0][0]!=extended[-1][0] and
            current()["Position"]=="1" and int(current()["PlaylistRevision"])==int(before["PlaylistRevision"])+1,
            "Manual RANDOM cycle wrap")
    soap("Previous", expected_error=701)
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    require(shuffled_snapshot()==wrapped, "RANDOM to SHUFFLE reordered")
    soap("SetAVTransportURI", CurrentURI="", CurrentURIMetaData="")
    idle("Stopped RANDOM boundaries, no-op, slot and cycle checks complete")

    # Two full passes of distinct media; observe natural EOS at the wrap.
    soap("SetPlayMode", NewPlayMode="RANDOM")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    for uri in (B,C):
        soap("X_AppendPlaylistURI", NextURI=uri, NextURIMetaData=meta(uri))
    rows = shuffled_snapshot()
    original = set(rows)
    soap("Play", Speed=1)
    for i in range(2):
        before = current()
        wait_end(rows[i][2], rows[i+1][2], f"RANDOM pass 1 EOS {i+1}")
        after = current()
        require(after["Position"]==str(i+2) and after["CurrentURIMetaData"]==rows[i+1][3] and
                int(after["PlaylistRevision"])==int(before["PlaylistRevision"])+1,
                "First pass selection")
    before = current()
    selected = wait_end(rows[-1][2], {A,B,C}-{rows[-1][2]}, "RANDOM natural cycle wrap")
    wrapped = shuffled_snapshot()
    after = current()
    require(set(wrapped)==original and wrapped[0][2]==selected and
            wrapped[0][0]!=rows[-1][0] and after["Position"]=="1" and
            after["CurrentURIMetaData"]==wrapped[0][3] and
            int(after["PlaylistRevision"])==int(before["PlaylistRevision"])+1,
            "Autonomous wrap changed collection or revision")
    require("PREVIOUS" not in after["Actions"].split(","), "Cross-cycle Previous advertised")
    for i in range(2):
        wait_end(wrapped[i][2], wrapped[i+1][2], f"RANDOM pass 2 EOS {i+1}")
        require(current()["CurrentURIMetaData"]==wrapped[i+1][3], "Second pass metadata")
    before = current()
    soap("SetPlayMode", NewPlayMode="SHUFFLE")
    require(shuffled_snapshot()==wrapped and current()["PlaylistRevision"]==before["PlaylistRevision"],
            "Disable repeat must retain shuffled order")
    wait_end(wrapped[-1][2], "", "SHUFFLE terminal EOS after RANDOM")
    idle("Two complete randomized passes, then terminal unload")
    soap("SetPlayMode", NewPlayMode="RANDOM")
    soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=meta(A))
    soap("Play", Speed=1)
    before = current()
    wait_end(A,A,"Single-entry RANDOM restart",repeat=True)
    after = current()
    require(after["PlaylistRevision"]==before["PlaylistRevision"] and
            int(after["StateRevision"])>int(before["StateRevision"]) and after["Position"]=="1",
            "Single-entry RANDOM revision")
    soap("SetPlayMode", NewPlayMode="NORMAL")
    wait_end(A,"","Single-entry NORMAL terminal EOS")
    idle("RANDOM suite leaves renderer unloaded")


def main():
    global initial
    if len(sys.argv) != 2 or sys.argv[1] not in ("natural", "repeat", "repeat-all", "shuffle", "random"):
        raise SystemExit("Usage: test-autonomous-playback.py natural|repeat|repeat-all|shuffle|random")
    initial = proc()
    print(initial, flush=True)
    if "MainPID=0" in initial:
        raise RuntimeError("Renderer has no running process")
    {"natural": natural, "repeat": repeat, "repeat-all": repeat_all, "shuffle": finite_shuffle, "random": random_playback}[sys.argv[1]]()
    identity()
    print("PASS: autonomous playback suite; process and invocation unchanged", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, ValueError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        print("State left intact; inspect diagnostics before restarting.", file=sys.stderr)
        sys.exit(1)
