#!/usr/bin/env python3
"""Authorized live current-media, transport timing and state notification regression."""
import http.server
import runpy
import socket
import sys
import threading
import time
from pathlib import Path

helpers = runpy.run_path(str(Path(__file__).with_name("test-playlist-reporting.py")))
soap, require, proc, event, http_request = (helpers[k] for k in
    ("soap", "require", "proc", "event", "http_request"))
A, B, C, META, URL, EVENT, Callback = (helpers[k] for k in
    ("A", "B", "C", "META", "URL", "EVENT", "Callback"))


def seconds(value):
    h, m, s = map(int, value.split(":"))
    return h*3600 + m*60 + s


def current():
    return soap("X_GetCurrentMedia")


def rev(s):
    return int(s["StateRevision"])


def playlist(s):
    return int(s["PlaylistRevision"])


def validate(s, state, uri, position, total, pending, slot=""):
    require(s["CurrentTransportState"] == state and s["CurrentTransportStatus"] == "OK",
            "Unexpected transport state or status")
    require(s["CurrentURI"] == uri == s["TrackURI"], "Current and track URI disagree")
    require(s["CurrentURIMetaData"] == s["TrackMetaData"], "Live metadata mismatch")
    require(s["Position"] == str(position) and s["TotalCount"] == str(total) and
            s["PendingCount"] == str(pending), "Indexed counts")
    require(s["NrTracks"] == s["Track"] == ("1" if uri else "0"), "Standard track count")
    require(s["NextURI"] == slot and s["NextURIMetaData"] == META.get(slot, ""), "Standard next slot")
    if uri:
        require(s["TrackMetaData"] == META[uri], "Current metadata")
    else:
        require(s["TrackMetaData"] == "" and s["Actions"] == "", "Idle metadata/actions")
        require(s["MediaDuration"] == s["TrackDuration"] == s["RelTime"] == "0:00:00",
                "Idle timing")
    if state == "STOPPED":
        require(s["RelTime"] == "0:00:00", "Stopped position must be zero")


def legacy(s):
    # Only compare at stationary states; distinct requests are not one transaction.
    for action, names in (
        ("GetTransportInfo", ("CurrentTransportState", "CurrentTransportStatus", "CurrentSpeed")),
        ("GetMediaInfo", ("NrTracks", "MediaDuration", "CurrentURI", "CurrentURIMetaData", "NextURI", "NextURIMetaData")),
        ("GetPositionInfo", ("Track", "TrackDuration", "TrackURI", "TrackMetaData", "RelTime")),
        ("GetTransportSettings", ("PlayMode",)),
        ("GetCurrentTransportActions", ("Actions",)),
        ("X_GetPlaylistPosition", ("Position", "TotalCount")),
        ("X_GetPlaylistInfo", ("PendingCount",)),
    ):
        old = soap(action)
        require(all(old[name] == s[name] for name in names), f"{action}: snapshot differs")


def wait_position(minimum, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        s = current()
        require(s["CurrentTransportState"] == "PLAYING", "Unexpected playback state")
        if seconds(s["TrackDuration"]) > 20 and seconds(s["RelTime"]) >= minimum:
            return s
        time.sleep(0.5)
    raise RuntimeError("Playback timing did not advance")


def run():
    initial = proc()
    require("MainPID=0" not in initial, "No renderer process")
    idle = current()
    validate(idle, "NO_MEDIA_PRESENT", "", 0, 0, 0)
    legacy(idle)
    soap("X_GetCurrentMedia", fault=718, instance="1")
    require(rev(current()) == rev(idle), "Getter/fault mutated state")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.connect((URL.hostname, URL.port))
        host = probe.getsockname()[0]
    server = http.server.ThreadingHTTPServer((host, 0), Callback)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    sid = None
    try:
        status, headers, _ = http_request("SUBSCRIBE", EVENT, {
            "CALLBACK": f"<http://{host}:{server.server_port}/notify>",
            "NT": "upnp:event", "TIMEOUT": "Second-300"
        })
        require(status == 200 and "sid" in headers, "GENA subscribe failed")
        sid = headers["sid"]
        event(sid, rev(idle), "X_StateRevision")
        print("PASS: initial idle snapshot, legacy consistency and GENA", flush=True)

        def changed(before, after, playlist_changed=False):
            require(rev(after) > rev(before), "State revision did not advance")
            require((playlist(after) > playlist(before)) if playlist_changed else
                    (playlist(after) == playlist(before)), "Unexpected playlist revision")
            event(sid, rev(after), "X_StateRevision")

        soap("SetAVTransportURI", CurrentURI=A, CurrentURIMetaData=META[A])
        loaded = current()
        validate(loaded, "STOPPED", A, 1, 1, 0)
        legacy(loaded)
        changed(idle, loaded, True)
        soap("X_AppendPlaylistURI", NextURI=C, NextURIMetaData=META[C])
        queued = current()
        changed(loaded, queued, True)
        soap("SetNextAVTransportURI", NextURI=B, NextURIMetaData=META[B])
        slot = current()
        validate(slot, "STOPPED", A, 1, 2, 1, B)
        changed(queued, slot, True)
        print("PASS: loaded media, queue and independent slot", flush=True)

        # Choose a different mode even if the renderer was previously left in repeat.
        newmode = "REPEAT_ONE" if slot["PlayMode"] == "NORMAL" else "NORMAL"
        soap("SetPlayMode", NewPlayMode=newmode)
        mode = current()
        require(mode["PlayMode"] == newmode, "Mode not reported")
        changed(slot, mode)
        soap("SetPlayMode", NewPlayMode=newmode)
        require(rev(current()) == rev(mode), "No-op mode change mutated state")
        soap("Play", Speed=1)
        playing = wait_position(2)
        validate(playing, "PLAYING", A, 1, 2, 1, B)
        changed(mode, playing)
        ticking = wait_position(seconds(playing["RelTime"]) + 2)
        require(rev(ticking) == rev(playing) and playlist(ticking) == playlist(playing),
                "Ordinary position ticks changed revision")
        print("PASS: playback timing advances without revision churn", flush=True)

        soap("Pause")
        paused = current()
        validate(paused, "PAUSED_PLAYBACK", A, 1, 2, 1, B)
        changed(ticking, paused)
        time.sleep(2)
        held = current()
        require(held == paused, "Paused snapshot changed")
        legacy(held)
        print("PASS: pause freezes cached timing and notifies state", flush=True)
        soap("Play", Speed=1)
        resumed = wait_position(seconds(held["RelTime"]) + 2)
        changed(held, resumed)
        soap("Stop")
        stopped = current()
        validate(stopped, "STOPPED", A, 1, 2, 1, B)
        legacy(stopped)
        changed(resumed, stopped)
        print("PASS: resume and Stop retain collection, reset position", flush=True)

        soap("Next")
        next_media = current()
        validate(next_media, "STOPPED", B, 2, 3, 1)
        changed(stopped, next_media, True)
        soap("Previous")
        previous = current()
        validate(previous, "STOPPED", A, 1, 3, 2)
        changed(next_media, previous, True)
        soap("SetPlayMode", NewPlayMode="NORMAL")
        before = current()
        if before["PlayMode"] != previous["PlayMode"]:
            changed(previous, before)
        soap("SetAVTransportURI", CurrentURI="", CurrentURIMetaData="")
        unloaded = current()
        validate(unloaded, "NO_MEDIA_PRESENT", "", 0, 0, 0)
        legacy(unloaded)
        changed(before, unloaded, True)
        require(proc() == initial, "Process identity changed")
        print("PASS: selection, unload, state revisions and process continuity", flush=True)
    finally:
        if sid:
            try:
                http_request("UNSUBSCRIBE", EVENT, {"SID": sid})
            except OSError:
                pass
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    try:
        run()
    except (RuntimeError, OSError, ValueError, KeyError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        print("State left intact; inspect diagnostics before restarting.", file=sys.stderr)
        sys.exit(1)
