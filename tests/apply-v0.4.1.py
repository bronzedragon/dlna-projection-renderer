#!/usr/bin/env python3
"""Apply Projection Renderer v0.4.1 to the tested v0.4.0a source tree."""
from pathlib import Path
import difflib
import sys

path = Path('src/upnp_transport.c')
original = path.read_text()
gst = Path('src/output_gstreamer.c').read_text()
if 'EOS-driven transitions enabled' not in gst or 'G_CALLBACK(prepare_next_stream)' in gst:
    sys.exit('ABORT: expected v0.4.0a EOS-driven GStreamer baseline')
source = original

def edit(old, new, label):
    global source
    if source.count(old) != 1:
        sys.exit('ABORT: unexpected source anchor: ' + label)
    source = source.replace(old, new, 1)
    print('PASS:', label)

edit('\tTRANSPORT_CMD_COUNT\n};', '''    TRANSPORT_CMD_X_APPEND_PLAYLIST_URI,
    TRANSPORT_CMD_X_CLEAR_PLAYLIST,
    TRANSPORT_CMD_X_GET_PLAYLIST_INFO,
\tTRANSPORT_CMD_COUNT
};''', 'vendor action identifiers')
edit('\tTRANSPORT_VAR_COUNT\n} transport_variable_t;', '''    TRANSPORT_VAR_X_PENDING_COUNT,
\tTRANSPORT_VAR_COUNT
} transport_variable_t;''', 'pending count variable')
edit('static struct argument *argument_list[] = {', '''/* Projection Renderer vendor extensions. */
static struct argument arguments_x_append_playlist_uri[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "NextURI", PARAM_DIR_IN, TRANSPORT_VAR_NEXT_AV_URI },
    { "NextURIMetaData", PARAM_DIR_IN, TRANSPORT_VAR_NEXT_AV_URI_META },
    { NULL }
};

static struct argument arguments_x_clear_playlist[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { NULL }
};

static struct argument arguments_x_get_playlist_info[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "PendingCount", PARAM_DIR_OUT, TRANSPORT_VAR_X_PENDING_COUNT },
    { NULL }
};

static struct argument *argument_list[] = {''', 'vendor action arguments')
edit('\t[TRANSPORT_CMD_COUNT] =\tNULL', '''    [TRANSPORT_CMD_X_APPEND_PLAYLIST_URI] = arguments_x_append_playlist_uri,
    [TRANSPORT_CMD_X_CLEAR_PLAYLIST] = arguments_x_clear_playlist,
    [TRANSPORT_CMD_X_GET_PLAYLIST_INFO] = arguments_x_get_playlist_info,
\t[TRANSPORT_CMD_COUNT] =\tNULL''', 'register vendor arguments')
edit('// Transport uri always comes in uri/meta pairs.', '''/* All playlist mutations occur under service_lock(). The explicitly
 * queued standard NextURI remains a separate, replaceable slot. */
#define PROJECTION_MAX_PENDING 255
#define PROJECTION_MAX_URI_BYTES 4096
#define PROJECTION_MAX_META_BYTES 65536

struct projection_playlist_entry {
    char *uri;
    char *meta;
};

static GQueue projection_pending_ = G_QUEUE_INIT;

static void projection_free_entry(struct projection_playlist_entry *entry) {
    g_free(entry->uri);
    g_free(entry->meta);
    g_free(entry);
}

static void projection_update_pending_count(void) {
    char count[24];
    g_snprintf(count, sizeof(count), "%u", g_queue_get_length(&projection_pending_));
    replace_var(TRANSPORT_VAR_X_PENDING_COUNT, count);
}

static void projection_clear_playlist(void) {
    struct projection_playlist_entry *entry;
    while ((entry = g_queue_pop_head(&projection_pending_)) != NULL)
        projection_free_entry(entry);
    projection_update_pending_count();
}

static void projection_clear_all_pending(void) {
    projection_clear_playlist();
    replace_var(TRANSPORT_VAR_NEXT_AV_URI, "");
    replace_var(TRANSPORT_VAR_NEXT_AV_URI_META, "");
}

static int projection_validate_instance(struct action_event *event) {
    const char *instance = upnp_get_string(event, "InstanceID");
    if (!instance) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Missing InstanceID");
        return 0;
    }
    if (strcmp(instance, "0") != 0) {
        upnp_set_error(event, UPNP_TRANSPORT_E_INVALID_IID, "Invalid InstanceID");
        return 0;
    }
    return 1;
}

static int x_append_playlist_uri(struct action_event *event) {
    if (!projection_validate_instance(event))
        return -1;

    const char *uri = upnp_get_string(event, "NextURI");
    const char *meta = upnp_get_string(event, "NextURIMetaData");
    if (!uri || !*uri || !meta || strlen(uri) > PROJECTION_MAX_URI_BYTES ||
        strlen(meta) > PROJECTION_MAX_META_BYTES) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Invalid URI or metadata");
        return -1;
    }

    /* Validate an absolute HTTP(S) URI without fetching it. */
    GUri *parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, NULL);
    if (!parsed || !g_uri_get_host(parsed) || !*g_uri_get_host(parsed) ||
        (g_strcmp0(g_uri_get_scheme(parsed), "http") != 0 &&
         g_strcmp0(g_uri_get_scheme(parsed), "https") != 0)) {
        if (parsed) g_uri_unref(parsed);
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Expected absolute HTTP(S) URI");
        return -1;
    }
    g_uri_unref(parsed);

    int rc = 0;
    service_lock();
    if (transport_state_ != TRANSPORT_STOPPED || !*get_var(TRANSPORT_VAR_AV_URI)) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA,
                       "Set first URI while stopped before loading playlist");
        rc = -1;
    } else if (g_queue_get_length(&projection_pending_) >= PROJECTION_MAX_PENDING) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA, "Playlist capacity exceeded");
        rc = -1;
    } else {
        struct projection_playlist_entry *entry = g_new0(struct projection_playlist_entry, 1);
        entry->uri = g_strdup(uri);
        entry->meta = g_strdup(meta);
        g_queue_push_tail(&projection_pending_, entry);
        projection_update_pending_count();
        Log_info("transport", "PLAYLIST: Appended; pending=%u",
                 g_queue_get_length(&projection_pending_));
    }
    service_unlock();
    return rc;
}

static int x_clear_playlist(struct action_event *event) {
    if (!projection_validate_instance(event))
        return -1;
    service_lock();
    projection_clear_playlist();
    Log_info("transport", "PLAYLIST: Pending playlist cleared");
    service_unlock();
    return 0;
}

static int x_get_playlist_info(struct action_event *event) {
    if (!projection_validate_instance(event))
        return -1;
    upnp_append_variable(event, TRANSPORT_VAR_X_PENDING_COUNT, "PendingCount");
    return 0;
}

// Transport uri always comes in uri/meta pairs.''', 'queue storage, validation and SOAP handlers')
edit('''\tservice_lock();
\tconst char *meta = upnp_get_string(event, "CurrentURIMetaData");
\t// Transport URI/Meta set now, current URI/Meta when it starts playing.''', '''\tconst char *meta = upnp_get_string(event, "CurrentURIMetaData");
    if (!meta) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Missing CurrentURIMetaData");
        return -1;
    }
\tservice_lock();
    projection_clear_all_pending();
\t// Transport URI/Meta set now, current URI/Meta when it starts playing.''', 'new media clears prior pending entries')
edit('''static int stop(struct action_event *event)
{
\tif (!has_instance_id(event)) {
\t\treturn -1;
\t}

\tservice_lock();''', '''static int stop(struct action_event *event)
{
\tif (!has_instance_id(event)) {
\t\treturn -1;
\t}

\tservice_lock();
    projection_clear_all_pending();''', 'explicit Stop discards pending media')
edit('''        if (transport_state_ == TRANSPORT_PLAYING &&
            strlen(get_var(TRANSPORT_VAR_NEXT_AV_URI)) > 0) {

            char *next_uri = g_strdup(
                get_var(TRANSPORT_VAR_NEXT_AV_URI));

            char *next_meta = g_strdup(
                get_var(TRANSPORT_VAR_NEXT_AV_URI_META));''', '''        /* Standard NextURI takes priority. Internal playlist entries
         * advance in NORMAL mode; REPEAT_ONE holds the current track. */
        if (transport_state_ == TRANSPORT_PLAYING &&
            (strlen(get_var(TRANSPORT_VAR_NEXT_AV_URI)) > 0 ||
             (!g_queue_is_empty(&projection_pending_) &&
              strcmp(get_var(TRANSPORT_VAR_CUR_PLAY_MODE), "REPEAT_ONE") != 0))) {

            char *next_uri;
            char *next_meta;
            if (strlen(get_var(TRANSPORT_VAR_NEXT_AV_URI)) > 0) {
                next_uri = g_strdup(get_var(TRANSPORT_VAR_NEXT_AV_URI));
                next_meta = g_strdup(get_var(TRANSPORT_VAR_NEXT_AV_URI_META));
            } else {
                struct projection_playlist_entry *entry = g_queue_pop_head(&projection_pending_);
                next_uri = entry->uri;
                next_meta = entry->meta;
                g_free(entry);
                projection_update_pending_count();
                Log_info("transport", "PLAYLIST: Advancing; pending=%u",
                         g_queue_get_length(&projection_pending_));
            }''', 'consume playlist entries at EOS under transport mutex')
edit('''            Log_error("transport",
                      "QUEUE: Next track failed");

            output_stop();''', '''            Log_error("transport",
                      "QUEUE: Next track failed");

            projection_clear_all_pending();
            output_stop();''', 'discard pending media on synchronous transition failure')
edit('''    case PLAY_STOPPED:
\t\treplace_transport_uri_and_meta("", "");''', '''    case PLAY_STOPPED:
        projection_clear_all_pending();
\t\treplace_transport_uri_and_meta("", "");''', 'clear queue at terminal EOS')
edit('\t[TRANSPORT_CMD_COUNT] =                  {NULL, NULL}', '''    [TRANSPORT_CMD_X_APPEND_PLAYLIST_URI] = {"X_AppendPlaylistURI", x_append_playlist_uri},
    [TRANSPORT_CMD_X_CLEAR_PLAYLIST] = {"X_ClearPlaylist", x_clear_playlist},
    [TRANSPORT_CMD_X_GET_PLAYLIST_INFO] = {"X_GetPlaylistInfo", x_get_playlist_info},
\t[TRANSPORT_CMD_COUNT] =                  {NULL, NULL}''', 'register vendor action handlers')
edit('\t\t{TRANSPORT_VAR_COUNT, NULL, NULL, EV_NO, DATATYPE_UNKNOWN, NULL, NULL }', '''        {TRANSPORT_VAR_X_PENDING_COUNT, "X_PendingCount", "0",
         EV_NO, DATATYPE_UI4, NULL, NULL},
\t\t{TRANSPORT_VAR_COUNT, NULL, NULL, EV_NO, DATATYPE_UNKNOWN, NULL, NULL }''', 'publish pending count in SCPD')
edit('''\t// Times and counters should not be evented.''', '''    /* Avoid sending vendor queue count in standard LastChange events. */
    UPnPLastChangeCollector_add_ignore(service->last_change,
                                      TRANSPORT_VAR_X_PENDING_COUNT);
\t// Times and counters should not be evented.''', 'keep queue count out of standard event stream')

patch = ''.join(difflib.unified_diff(original.splitlines(keepends=True), source.splitlines(keepends=True), fromfile='a/src/upnp_transport.c', tofile='b/src/upnp_transport.c'))
if '--check' in sys.argv:
    print('PASS: all anchors validated; no source files changed')
    sys.exit(0)
backup = Path('../v0.4.1-prepatch')
patch_path = Path('../patches/0004-native-playlist-queue.patch')
if backup.exists() or patch_path.exists():
    sys.exit('ABORT: backup or patch already exists; source unchanged')
backup.mkdir()
(backup / path.name).write_text(original)
patch_path.parent.mkdir(exist_ok=True)
patch_path.write_text(patch)
path.write_text(source)
print('PASS: v0.4.1 source patch applied')
print('Backup:', backup, '\nPatch:', patch_path)
