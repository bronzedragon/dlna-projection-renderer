#!/usr/bin/env python3
"""DLNA Renderer OS v0.4.1a, apply on v0.4.1 (EOS-driven baseline)."""
from pathlib import Path
import difflib
import sys

paths = [Path('src/upnp_transport.c'), Path('src/output_gstreamer.c')]
original = {p: p.read_text() for p in paths}
avt, gst = paths
source = original[avt]
output = original[gst]

def edit(s, old, new, label):
    if s.count(old) != 1:
        sys.exit('ABORT: unexpected anchor: ' + label)
    print('PASS:', label)
    return s.replace(old, new, 1)

def a(old, new, label):
    global source
    source = edit(source, old, new, label)

def g(old, new, label):
    global output
    output = edit(output, old, new, label)

def section(start, end, new, label):
    global source
    if source.count(start) != 1 or source.count(end) != 1:
        sys.exit('ABORT: unexpected section: ' + label)
    i, j = source.index(start), source.index(end)
    if j <= i:
        sys.exit('ABORT: invalid section: ' + label)
    source = source[:i] + new + '\n\n' + source[j:]
    print('PASS:', label)

if 'X_AppendPlaylistURI' not in source or 'EOS-driven transitions enabled' not in output or 'G_CALLBACK(prepare_next_stream)' in output:
    sys.exit('ABORT: expected v0.4.1 queue and EOS-driven baseline')
a('static enum transport_state transport_state_ = TRANSPORT_STOPPED;',
  'static enum transport_state transport_state_ = TRANSPORT_NO_MEDIA_PRESENT;', 'initial internal state')
a('new_state < TRANSPORT_NO_MEDIA_PRESENT', 'new_state <= TRANSPORT_NO_MEDIA_PRESENT', 'allow NO_MEDIA_PRESENT')
a('''\tif (!replace_var(TRANSPORT_VAR_TRANSPORT_STATE,
\t\t\t transport_states[new_state])) {
\t\treturn;  // no change.
\t}''', '''\treplace_var(TRANSPORT_VAR_TRANSPORT_STATE, transport_states[new_state]);''', 'refresh actions even if state unchanged')
a('''\tcase TRANSPORT_STOPPED:
\t\tif (strlen(get_var(TRANSPORT_VAR_AV_URI)) == 0) {
\t\t\tavailable_actions = "PLAY";
\t\t} else {
\t\t\tavailable_actions = "PLAY,SEEK";
\t\t}
\t\tbreak;''', '''\tcase TRANSPORT_STOPPED:
\t\tavailable_actions = "PLAY";
\t\tbreak;
\tcase TRANSPORT_NO_MEDIA_PRESENT:
\t\tavailable_actions = "";
\t\tbreak;''', 'state-dependent advertised actions')
a('''\tcase TRANSPORT_RECORDING:
\tcase TRANSPORT_NO_MEDIA_PRESENT:
\t\t// We should not switch to this state.''', '''\tcase TRANSPORT_RECORDING:
\t\t// We should not switch to this state.''', 'remove duplicate idle switch case')
a('// Callback from our output if the song meta data changed.', '''/* Called with the transport mutex held and output already stopped. */
static void projection_reset_times(void) {
    replace_var(TRANSPORT_VAR_CUR_TRACK_DUR, kZeroTime);
    replace_var(TRANSPORT_VAR_CUR_MEDIA_DUR, kZeroTime);
    replace_var(TRANSPORT_VAR_REL_TIME_POS, kZeroTime);
}

static void projection_unload_media(void) {
    projection_clear_all_pending();
    output_set_uri("", NULL);
    replace_transport_uri_and_meta("", "");
    replace_current_uri_and_meta("", "");
    projection_reset_times();
    change_transport_state(TRANSPORT_NO_MEDIA_PRESENT);
    Log_info("transport", "MEDIA: Unloaded; idle");
}

// Callback from our output if the song meta data changed.''', 'common media unload and time reset')
a('''\tconst char *original_xml = get_var(TRANSPORT_VAR_AV_URI_META);
\tchar *didl = SongMetaData_to_DIDL(meta, original_xml);
\tservice_lock();''', '''\tservice_lock();
    if (transport_state_ != TRANSPORT_PLAYING &&
        transport_state_ != TRANSPORT_PAUSED_PLAYBACK) {
        service_unlock();
        return;
    }
\tconst char *original_xml = get_var(TRANSPORT_VAR_AV_URI_META);
\tchar *didl = SongMetaData_to_DIDL(meta, original_xml);''', 'do not publish stream metadata while idle/stopped')
section('static int set_avtransport_uri(struct action_event *event)', 'static int set_next_avtransport_uri(struct action_event *event)', '''static int set_avtransport_uri(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    const char *uri = upnp_get_string(event, "CurrentURI");
    const char *meta = upnp_get_string(event, "CurrentURIMetaData");
    if (!uri || !meta) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Missing URI or metadata");
        return -1;
    }
    service_lock();
    /* Loading a different URI is not Play. Stop old playback first. */
    if (transport_state_ != TRANSPORT_NO_MEDIA_PRESENT &&
        transport_state_ != TRANSPORT_STOPPED && output_stop() != 0) {
        upnp_set_error(event, 501, "Unable to stop current media");
        service_unlock();
        return -1;
    }
    if (!*uri) {
        projection_unload_media();
    } else {
        projection_clear_all_pending();
        int needs_meta = replace_transport_uri_and_meta(uri, meta);
        replace_current_uri_and_meta(uri, meta);
        projection_reset_times();
        output_set_uri(uri, needs_meta ? update_meta_from_stream : NULL);
        change_transport_state(TRANSPORT_STOPPED);
        Log_info("transport", "MEDIA: Loaded; stopped");
    }
    service_unlock();
    return 0;
}''', 'load media stopped; empty URI unloads')
section('static int set_next_avtransport_uri(struct action_event *event)', 'static int get_transport_info(struct action_event *event)', '''static int set_next_avtransport_uri(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    const char *uri = upnp_get_string(event, "NextURI");
    const char *meta = upnp_get_string(event, "NextURIMetaData");
    if (!uri || !meta) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Missing next URI or metadata");
        return -1;
    }
    service_lock();
    if (*uri && !*get_var(TRANSPORT_VAR_AV_URI)) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA, "Load current media first");
        service_unlock();
        return -1;
    }
    replace_var(TRANSPORT_VAR_NEXT_AV_URI, uri);
    replace_var(TRANSPORT_VAR_NEXT_AV_URI_META, *uri ? meta : "");
    service_unlock();
    return 0;
}''', 'prevent orphaned next URI in idle state')
section('static int stop(struct action_event *event)', 'static void inform_play_transition_from_output(enum PlayFeedback fb)', '''static int stop(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    service_lock();
    if (transport_state_ != TRANSPORT_NO_MEDIA_PRESENT &&
        transport_state_ != TRANSPORT_STOPPED) {
        if (output_stop() != 0) {
            upnp_set_error(event, 501, "Unable to stop playback");
            service_unlock();
            return -1;
        }
        replace_var(TRANSPORT_VAR_REL_TIME_POS, kZeroTime);
        change_transport_state(TRANSPORT_STOPPED);
        Log_info("transport", "MEDIA: Stopped; media and pending queue retained");
    }
    service_unlock();
    return 0;
}''', 'Stop retains media and queue; idle Stop is harmless')
a('''        if (transport_state_ == TRANSPORT_STOPPED) {
            break;
        }''', '''        if (transport_state_ == TRANSPORT_STOPPED ||
            transport_state_ == TRANSPORT_NO_MEDIA_PRESENT) {
            break;
        }''', 'ignore late EOS while stopped/idle')
a('''            projection_clear_all_pending();
            output_stop();

            replace_transport_uri_and_meta("", "");
            replace_current_uri_and_meta("", "");
            change_transport_state(TRANSPORT_STOPPED);''', '''            if (output_stop() == 0) {
                projection_unload_media();
            } else {
                Log_error("transport", "QUEUE: Unable to release output");
            }''', 'unload following failed queued transition')
a('''                    replace_var(
                        TRANSPORT_VAR_REL_TIME_POS,
                        kZeroTime);

                    replace_var(
                        TRANSPORT_VAR_CUR_TRACK_DUR,
                        kZeroTime);''', '''                    projection_reset_times();''', 'reset time on track advance')
a('''        if (output_stop() != 0) {
            Log_error("gstreamer",
                      "EOS: Failed to release video output");
        }
    }
    /* fall through */
    case PLAY_STOPPED:
        projection_clear_all_pending();
\t\treplace_transport_uri_and_meta("", "");
\t\treplace_current_uri_and_meta("", "");
\t\tchange_transport_state(TRANSPORT_STOPPED);
\t\tbreak;''', '''        if (output_stop() != 0) {
            Log_error("gstreamer", "EOS: Failed to release video output");
            break;
        }
        projection_unload_media();
        break;
    }
    case PLAY_STOPPED:
        if (transport_state_ != TRANSPORT_NO_MEDIA_PRESENT &&
            transport_state_ != TRANSPORT_STOPPED) {
            projection_unload_media();
        }
        break;''', 'terminal EOS enters idle and unloads media')
section('static void *thread_update_track_time(void *userdata)', 'static int get_position_info(struct action_event *event)', '''static void *thread_update_track_time(void *userdata) {
    (void)userdata;
    char tbuf[32];
    for (;;) {
        usleep(500000);
        service_lock();
        /* Never restore cached timestamps while idle or stopped. */
        if (transport_state_ == TRANSPORT_PLAYING) {
            gint64 duration, position;
            if (output_get_position(&duration, &position) == 0) {
                if (duration >= 0) {
                    print_upnp_time(tbuf, sizeof(tbuf), duration);
                    replace_var(TRANSPORT_VAR_CUR_TRACK_DUR, tbuf);
                    replace_var(TRANSPORT_VAR_CUR_MEDIA_DUR, tbuf);
                }
                if (position >= 0) {
                    print_upnp_time(tbuf, sizeof(tbuf), position);
                    replace_var(TRANSPORT_VAR_REL_TIME_POS, tbuf);
                }
            }
        }
        service_unlock();
    }
    return NULL;
}''', 'prevent cached duration and position from leaking into idle')
a('''\t\t{TRANSPORT_VAR_TRANSPORT_STATE, "TransportState", "STOPPED",''', '''\t\t{TRANSPORT_VAR_TRANSPORT_STATE, "TransportState", "NO_MEDIA_PRESENT",''', 'initial advertised state')
a('''\t\t{TRANSPORT_VAR_CUR_MEDIA_DUR, "CurrentMediaDuration", "",''', '''\t\t{TRANSPORT_VAR_CUR_MEDIA_DUR, "CurrentMediaDuration", kZeroTime,''', 'initial zero media duration')
a('''\t\t{TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS, "CurrentTransportActions", "PLAY",''', '''\t\t{TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS, "CurrentTransportActions", "",''', 'initial empty action list')
g('''\tmeta_update_callback_ = meta_cb;
\tSongMetaData_clear(&song_meta_);''', '''\tmeta_update_callback_ = meta_cb;
    last_known_time_.duration = 0;
    last_known_time_.position = 0;
\tSongMetaData_clear(&song_meta_);''', 'reset GStreamer cached time for new URI')
g('''\tif (get_current_player_state() != GST_STATE_PLAYING) {
\t\treturn rc;  // playbin2 only returns valid values then.
\t}''', '''\tif (get_current_player_state() != GST_STATE_PLAYING) {
        return -1;  // Do not publish stale cached values while starting.
\t}''', 'publish only actual playing position')

modified = {avt: source, gst: output}
patch = ''.join(''.join(difflib.unified_diff(original[p].splitlines(True), modified[p].splitlines(True), fromfile='a/'+str(p), tofile='b/'+str(p))) for p in paths)
if '--check' in sys.argv:
    print('PASS: all anchors validated; no source files changed')
    sys.exit(0)
backup = Path('../v0.4.1a-prepatch')
patch_path = Path('../patches/0005-idle-stopped-media-lifecycle.patch')
if backup.exists() or patch_path.exists():
    sys.exit('ABORT: existing backup or patch; source unchanged')
backup.mkdir()
for p in paths:
    (backup / p.name).write_text(original[p])
patch_path.parent.mkdir(exist_ok=True)
patch_path.write_text(patch)
for p in paths:
    p.write_text(modified[p])
print('PASS: v0.4.1a source patch applied')
print('Backup:', backup, '\nPatch:', patch_path)
