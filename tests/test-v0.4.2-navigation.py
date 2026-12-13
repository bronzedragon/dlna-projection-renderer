#!/usr/bin/env python3
"""Manual navigation regression on the actual Pi (no full-duration EOS test).
Run from the repository root while renderer is idle. Disable competing
controller automations for the duration. Leaves the renderer idle on success.
On a failure, preserves the current state for diagnostics.
"""
import os
import xml.etree.ElementTree as ET
import subprocess
import sys
import time
from pathlib import Path
from xml.sax.saxutils import escape

A, B, C = [os.environ.get("MEDIA_URL_" + key) for key in "ABC"]
if not all((A, B, C)) or len({A, B, C}) != 3:
    raise SystemExit("Set MEDIA_URL_A, MEDIA_URL_B and MEDIA_URL_C to distinct MP4 URLs")
TITLES = {A: 'Navigation test A', B: 'Navigation test B', C: 'Navigation test C'}
SERVICE = os.environ.get("RENDERER_SERVICE", "projection-renderer.service")


def fail(message):
    raise RuntimeError(message)


def soap(action, expected_error=None, **args):
    command = [sys.executable, 'tests/avtransport.py', action,
               *(f'{k}={v}' for k, v in args.items())]
    result = subprocess.run(command, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=40)
    if expected_error is not None:
        # HTTP 500 is the envelope status; assert the actual SOAP fault code.
        try:
            xml = result.stdout.split("\nFAIL: ", 1)[0].strip()
            root = ET.fromstring(xml)
            code = root.find(".//{http://schemas.xmlsoap.org/soap/envelope/}Fault/detail/{urn:schemas-upnp-org:control-1-0}UPnPError/{urn:schemas-upnp-org:control-1-0}errorCode")
            actual = code.text if code is not None else None
        except ET.ParseError:
            actual = None
        if result.returncode == 0 or actual != str(expected_error):
            fail(f'{action}: expected SOAP fault {expected_error}, got {actual}\n{result.stdout}')
        print(f'PASS: {action} rejected with {expected_error}')
        return {}
    if result.returncode != 0 or f'PASS: {action}' not in result.stdout:
        fail(f'{action}: SOAP failure\n{result.stdout}')
    return dict(line.strip().split(':', 1) for line in result.stdout.splitlines()
                if line.startswith('  ') and ':' in line)


def equal(actual, expected, field):
    if actual != expected:
        fail(f'{field}: expected {expected!r}, received {actual!r}')


def fields(action):
    return {k: v.strip() for k, v in soap(action).items()}


def meta(uri):
    return ('<DIDL-Lite xmlns="urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/" '
            'xmlns:dc="http://purl.org/dc/elements/1.1/" '
            'xmlns:upnp="urn:schemas-upnp-org:metadata-1-0/upnp/">'
            f'<item id="{(A, B, C).index(uri) + 1}" parentID="0" restricted="1">'
            f'<dc:title>{escape(TITLES[uri])}</dc:title>'
            '<upnp:class>object.item.videoItem</upnp:class>'
            f'<res protocolInfo="http-get:*:video/mp4:*">{escape(uri)}</res>'
            '</item></DIDL-Lite>')


def proc():
    return subprocess.check_output(['systemctl', 'show', SERVICE, '-p', 'MainPID',
                                    '-p', 'NRestarts', '-p', 'InvocationID'], text=True).strip()


def check(label, uri, position, total, pending, state, actions, slot=''):
    transport = fields('GetTransportInfo')
    media = fields('GetMediaInfo')
    track = fields('GetPositionInfo')
    counts = fields('X_GetPlaylistPosition')
    queued = fields('X_GetPlaylistInfo')
    advertised = fields('GetCurrentTransportActions')
    equal(transport.get('CurrentTransportState'), state, 'TransportState')
    equal(transport.get('CurrentTransportStatus'), 'OK', 'TransportStatus')
    equal(media.get('CurrentURI'), uri, 'CurrentURI')
    equal(media.get('NextURI'), slot, 'NextURI')
    equal(track.get('TrackURI'), uri, 'TrackURI')
    equal(track.get('Track'), '1' if uri else '0', 'Track')
    equal(counts.get('Position'), str(position), 'Position')
    equal(counts.get('TotalCount'), str(total), 'TotalCount')
    equal(queued.get('PendingCount'), str(pending), 'PendingCount')
    equal(set(filter(None, advertised.get('Actions', '').split(','))), set(actions), 'Actions')
    if uri:
        if TITLES[uri] not in track.get('TrackMetaData', ''):
            fail('Track metadata lost')
    else:
        equal(track.get('RelTime'), '0:00:00', 'RelTime')
        equal(track.get('TrackMetaData'), '', 'TrackMetaData')
    print('PASS:', label, flush=True)


def main():
    if not Path('tests/avtransport.py').is_file():
        fail('Run from the repository root')
    initial = proc()
    print(initial, flush=True)
    equal(fields('GetTransportInfo').get('CurrentTransportState'), 'NO_MEDIA_PRESENT', 'Initial state')
    # Check that the new endpoint exists before modifying media.
    check('Initial idle state', '', 0, 0, 0, 'NO_MEDIA_PRESENT', [])
    soap('SetPlayMode', NewPlayMode='NORMAL')
    soap('SetAVTransportURI', CurrentURI=A, CurrentURIMetaData=meta(A))
    soap('X_AppendPlaylistURI', NextURI=C, NextURIMetaData=meta(C))
    soap('SetNextAVTransportURI', NextURI=B, NextURIMetaData=meta(B))
    check('Independent standard slot and pending collection', A, 1, 2, 1,
          'STOPPED', ['PLAY', 'NEXT'], B)
    soap('Previous', expected_error=701)
    soap('Next')
    check('Stopped Next inserts standard slot before internal queue', B, 2, 3, 1,
          'STOPPED', ['PLAY', 'NEXT', 'PREVIOUS'])
    soap('Previous')
    check('Stopped Previous restores original metadata', A, 1, 3, 2,
          'STOPPED', ['PLAY', 'NEXT'])
    soap('Play', Speed=1)
    time.sleep(5)
    soap('Next')
    time.sleep(5)
    check('Playing Next', B, 2, 3, 1, 'PLAYING', ['PAUSE', 'STOP', 'SEEK', 'NEXT', 'PREVIOUS'])
    soap('SetPlayMode', NewPlayMode='REPEAT_ONE')
    soap('Next')
    time.sleep(5)
    check('Next overrides repeat-one', C, 3, 3, 0, 'PLAYING', ['PAUSE', 'STOP', 'SEEK', 'PREVIOUS'])
    equal(fields('GetTransportSettings').get('PlayMode'), 'REPEAT_ONE', 'PlayMode')
    soap('Next', expected_error=701)
    soap('Previous')
    time.sleep(5)
    check('Playing Previous preserves repeat-one', B, 2, 3, 1,
          'PLAYING', ['PAUSE', 'STOP', 'SEEK', 'NEXT', 'PREVIOUS'])
    equal(fields('GetTransportSettings').get('PlayMode'), 'REPEAT_ONE', 'PlayMode')
    soap('Pause')
    check('Paused state retains navigation', B, 2, 3, 1,
          'PAUSED_PLAYBACK', ['PLAY', 'STOP', 'SEEK', 'NEXT', 'PREVIOUS'])
    soap('Previous')
    check('Paused navigation selects without playback', A, 1, 3, 2,
          'STOPPED', ['PLAY', 'NEXT'])
    soap('SetPlayMode', NewPlayMode='NORMAL')
    soap('Play', Speed=1)
    time.sleep(5)
    soap('Stop')
    check('Stop preserves indexed collection', A, 1, 3, 2, 'STOPPED', ['PLAY', 'NEXT'])
    soap('Next')
    soap('X_ClearPlaylist')
    check('Clear removes forward entries but retains history', B, 2, 2, 0,
          'STOPPED', ['PLAY', 'PREVIOUS'])
    soap('SetAVTransportURI', CurrentURI='', CurrentURIMetaData='')
    check('Unload clears session', '', 0, 0, 0, 'NO_MEDIA_PRESENT', [])
    equal(proc(), initial, 'Service process identity')
    print('PASS: Same process/invocation; manual navigation acceptance complete')
    print('Natural EOS, repeat-one cycles, physical display quality and near-EOS race tests remain separate.')


if __name__ == '__main__':
    try:
        main()
    except (RuntimeError, OSError, subprocess.SubprocessError) as exc:
        print(f'FAIL: {exc}', file=sys.stderr)
        print('State left intact for inspection. Do not restart before checking logs/core dumps.', file=sys.stderr)
        sys.exit(1)
