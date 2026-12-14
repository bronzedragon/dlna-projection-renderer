#!/usr/bin/env python3
"""Authorized idle bench test: reports, revision and actual GENA delivery."""
import http.client
import http.server
import os
import queue
import socket
import subprocess
import sys
import threading
import time
import urllib.parse
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

SOAP = "http://schemas.xmlsoap.org/soap/envelope/"
AVT = "urn:schemas-upnp-org:service:AVTransport:1"
CONTROL = "/upnp/control/rendertransport1"
EVENT = "/upnp/event/rendertransport1"
URL = urllib.parse.urlsplit(os.environ["RENDERER_URL"])
SERVICE = os.environ.get("RENDERER_SERVICE", "projection-renderer.service")
A, B, C = [os.environ["MEDIA_URL_" + x] for x in "ABC"]
if len({A, B, C}) != 3:
    raise SystemExit("Set three distinct media URLs")
META = {
    u: '<DIDL-Lite xmlns="urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/" '
       'xmlns:dc="http://purl.org/dc/elements/1.1/">'
       '<item id="1" parentID="0" restricted="1">'
       f'<dc:title>{escape("Test & <playlist> \"entry\" " + label)}</dc:title>'
       f'<res>{escape(u)}</res></item></DIDL-Lite>'
    for u, label in zip((A, B, C), "ABC")
}


def require(condition, label):
    if not condition:
        raise RuntimeError(label)


def http_request(method, path, headers=None, body=None):
    conn = http.client.HTTPConnection(URL.hostname, URL.port, timeout=10)
    try:
        conn.request(method, path, body=body, headers=headers or {})
        response = conn.getresponse()
        return response.status, dict((k.lower(), v) for k, v in response.getheaders()), response.read()
    finally:
        conn.close()


def soap(action, fault=None, instance="0", **kwargs):
    envelope = ET.Element(f"{{{SOAP}}}Envelope")
    body = ET.SubElement(envelope, f"{{{SOAP}}}Body")
    command = ET.SubElement(body, f"{{{AVT}}}{action}")
    for name, value in dict(InstanceID=instance, **kwargs).items():
        ET.SubElement(command, name).text = str(value)
    status, _, data = http_request("POST", CONTROL, {
        "Content-Type": 'text/xml; charset="utf-8"',
        "SOAPACTION": f'"{AVT}#{action}"'
    }, ET.tostring(envelope, encoding="utf-8"))
    root = ET.fromstring(data)
    if fault is not None:
        code = root.find(".//{urn:schemas-upnp-org:control-1-0}errorCode")
        require(status == 500 and code is not None and code.text == str(fault),
                f"{action}: expected SOAP fault {fault}")
        return {}
    require(status == 200, f"{action}: unexpected HTTP {status}")
    response = root.find(f".//{{{AVT}}}{action}Response")
    require(response is not None, f"{action}: missing response")
    return {e.tag.split("}")[-1]: e.text or "" for e in response}


def proc():
    return subprocess.check_output(["systemctl", "show", SERVICE, "-p", "MainPID",
                                    "-p", "InvocationID", "-p", "NRestarts"],
                                   text=True).strip()


def snapshot(position, entries, slot="", revision=None):
    r = soap("X_GetPlaylist")
    doc = ET.fromstring(r["Playlist"])
    rev = int(r["Revision"])
    require(doc.tag == "Playlist" and doc.get("version") == "1" and
            doc.get("revision") == str(rev), "Snapshot identity")
    if revision is not None:
        require(rev == revision, "Unexpected revision change")
    require(doc.get("position") == str(position) and
            doc.get("totalCount") == str(len(entries)) and
            doc.get("pendingCount") == str(max(0, len(entries) - position)) and
            doc.get("historyCount") == str(max(0, position - 1)), "Snapshot counts")
    require(doc.findtext("StandardNext/URI", "") == slot and
            doc.findtext("StandardNext/URIMetaData", "") == META.get(slot, ""),
            "Independent standard slot")
    actual = doc.findall("Entry")
    require(len(actual) == len(entries), "Entry count")
    for i, (item, uri) in enumerate(zip(actual, entries), 1):
        role = "history" if i < position else "current" if i == position else "pending"
        require(item.get("index") == str(i) and item.get("role") == role and
                item.findtext("URI", "") == uri and item.findtext("URIMetaData", "") == META[uri],
                "Entry ordering/metadata round trip")
        entry = soap("X_GetPlaylistEntry", Index=i)
        require(entry == {"Revision": str(rev), "URI": uri, "URIMetaData": META[uri]},
                "Individual entry differs from snapshot")
    h = soap("X_GetPlaybackHistory")
    history = ET.fromstring(h["History"])
    require(history.tag == "History" and h["Revision"] == str(rev) and
            history.get("revision") == str(rev) and
            [e.findtext("URI", "") for e in history.findall("Entry")] == entries[:max(0, position-1)],
            "History prefix")
    require(soap("X_GetPlaylistPosition") == {"Position": str(position), "TotalCount": str(len(entries))},
            "Legacy position/count")
    return rev


notifications = queue.Queue()


class Callback(http.server.BaseHTTPRequestHandler):
    def do_NOTIFY(self):
        length = int(self.headers.get("Content-Length", "0"))
        if not 0 < length <= 1024 * 1024:
            self.send_error(400)
            return
        body = self.rfile.read(length)
        notifications.put((self.headers.get("SID"), body))
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, *_):
        pass


def event(sid, revision, variable="X_PlaylistRevision"):
    end = time.monotonic() + 15
    while time.monotonic() < end:
        try:
            received_sid, body = notifications.get(timeout=max(0.1, end-time.monotonic()))
        except queue.Empty:
            break
        if received_sid != sid:
            continue
        xml = ET.fromstring(body)
        last = xml.find(".//{*}LastChange")
        if last is not None and last.text:
            change = ET.fromstring(last.text)
            for node in change.findall(".//{*}" + variable):
                if node.get("val") == str(revision):
                    return
    raise RuntimeError(f"No LastChange {variable} event for {revision}")


def run():
    initial = proc()
    require("MainPID=0" not in initial, "No renderer process")
    require(soap("GetTransportInfo")["CurrentTransportState"] == "NO_MEDIA_PRESENT", "Not idle")
    revision = snapshot(0, [])
    # Pick the actual local IPv4 address used to reach this bench renderer.
    # common.sh has already checked the renderer URL resolves locally.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.connect((URL.hostname, URL.port))
        host = probe.getsockname()[0]
    server = http.server.ThreadingHTTPServer((host, 0), Callback)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    sid = None
    try:
        status, headers, _ = http_request("SUBSCRIBE", EVENT, {
            "CALLBACK": f"<http://{host}:{server.server_port}/notify>",
            "NT": "upnp:event", "TIMEOUT": "Second-300"
        })
        require(status == 200 and "sid" in headers, "AVTransport SUBSCRIBE failed")
        sid = headers["sid"]
        event(sid, revision)
        print("PASS: initial GENA revision", flush=True)

        def mutate(action, position, entries, slot="", **kwargs):
            nonlocal revision
            soap(action, **kwargs)
            revision += 1
            snapshot(position, entries, slot, revision)
            event(sid, revision)
            print("PASS:", action, "revision and snapshot", flush=True)

        mutate("SetAVTransportURI", 1, [A], CurrentURI=A, CurrentURIMetaData=META[A])
        mutate("X_AppendPlaylistURI", 1, [A, C], NextURI=C, NextURIMetaData=META[C])
        mutate("SetNextAVTransportURI", 1, [A, C], B, NextURI=B, NextURIMetaData=META[B])
        soap("SetNextAVTransportURI", NextURI=B, NextURIMetaData=META[B])
        snapshot(1, [A, C], B, revision)
        soap("X_GetPlaylistEntry", fault=402, Index=0)
        soap("X_GetPlaylistEntry", fault=402, Index="bad")
        soap("X_GetPlaylistEntry", fault=402, Index=3)
        soap("X_GetPlaylist", fault=718, instance="1")
        soap("Previous", fault=701)
        snapshot(1, [A, C], B, revision)
        print("PASS: getters, rejected actions and identical slot write do not mutate", flush=True)
        mutate("Next", 2, [A, B, C])
        mutate("Previous", 1, [A, B, C])
        mutate("Next", 2, [A, B, C])
        mutate("X_ClearPlaylist", 2, [A, B])
        soap("X_ClearPlaylist")
        soap("SetPlayMode", NewPlayMode="REPEAT_ONE")
        snapshot(2, [A, B], revision=revision)
        soap("SetPlayMode", NewPlayMode="NORMAL")
        snapshot(2, [A, B], revision=revision)
        print("PASS: no-op clear and play mode preserve revision", flush=True)
        mutate("SetNextAVTransportURI", 2, [A, B], C, NextURI=C, NextURIMetaData=META[C])
        mutate("SetNextAVTransportURI", 2, [A, B], NextURI="", NextURIMetaData="")
        mutate("SetAVTransportURI", 0, [], CurrentURI="", CurrentURIMetaData="")
        soap("SetAVTransportURI", CurrentURI="", CurrentURIMetaData="")
        snapshot(0, [], revision=revision)
        require(proc() == initial, "Process identity changed")
        require(soap("GetTransportInfo")["CurrentTransportState"] == "NO_MEDIA_PRESENT", "Not idle")
        print("PASS: reporting, revision, GENA and process continuity", flush=True)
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
    except (RuntimeError, OSError, ValueError, ET.ParseError, KeyError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        print("Renderer state left intact for diagnostics.", file=sys.stderr)
        sys.exit(1)
