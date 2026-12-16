/* upnp_transport.c - UPnP AVTransport routines
 *
 * Copyright (C) 2005-2007   Ivo Clarysse
 *
 * This file is part of GMediaRender.
 *
 * GMediaRender is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * GMediaRender is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Library General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with GMediaRender; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 *
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "upnp_transport.h"

#ifndef _GNU_SOURCE
#  define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <assert.h>

#include <glib.h>

#include <upnp.h>
#include <pthread.h>

#include "output.h"
#include "logging.h"
#include "upnp_service.h"
#include "upnp_device.h"
#include "variable-container.h"
#include "xmlescape.h"
#include "playlist-order.h"

#define TRANSPORT_TYPE "urn:schemas-upnp-org:service:AVTransport:1"
#define TRANSPORT_SERVICE_ID "urn:upnp-org:serviceId:AVTransport"

#define TRANSPORT_SCPD_URL "/upnp/rendertransportSCPD.xml"
#define TRANSPORT_CONTROL_URL "/upnp/control/rendertransport1"
#define TRANSPORT_EVENT_URL "/upnp/event/rendertransport1"

// Namespace, see UPnP-av-AVTransport-v3-Service-20101231.pdf page 15
#define TRANSPORT_EVENT_XML_NS "urn:schemas-upnp-org:metadata-1-0/AVT/"

enum {
	TRANSPORT_CMD_GETCURRENTTRANSPORTACTIONS,
	TRANSPORT_CMD_GETDEVICECAPABILITIES,
	TRANSPORT_CMD_GETMEDIAINFO,
	TRANSPORT_CMD_GETPOSITIONINFO,
	TRANSPORT_CMD_GETTRANSPORTINFO,
	TRANSPORT_CMD_GETTRANSPORTSETTINGS,
	TRANSPORT_CMD_PAUSE,
	TRANSPORT_CMD_PLAY,
	TRANSPORT_CMD_SEEK,
	TRANSPORT_CMD_SETAVTRANSPORTURI,
	TRANSPORT_CMD_STOP,
	TRANSPORT_CMD_SETNEXTAVTRANSPORTURI,

	// Not implemented
	TRANSPORT_CMD_NEXT,
	TRANSPORT_CMD_PREVIOUS,
	TRANSPORT_CMD_SETPLAYMODE,
	//TRANSPORT_CMD_RECORD,
	//TRANSPORT_CMD_SETRECORDQUALITYMODE,

    TRANSPORT_CMD_X_APPEND_PLAYLIST_URI,
    TRANSPORT_CMD_X_CLEAR_PLAYLIST,
    TRANSPORT_CMD_X_GET_PLAYLIST_INFO,
    TRANSPORT_CMD_X_GET_PLAYLIST_POSITION,
    TRANSPORT_CMD_X_GET_PLAYLIST,
    TRANSPORT_CMD_X_GET_PLAYLIST_ENTRY,
    TRANSPORT_CMD_X_GET_PLAYBACK_HISTORY,
    TRANSPORT_CMD_X_GET_CURRENT_MEDIA,
	TRANSPORT_CMD_COUNT
};

enum UPNPTransportError {
	UPNP_TRANSPORT_E_TRANSITION_NA	= 701,
	UPNP_TRANSPORT_E_NO_CONTENTS	= 702,
	UPNP_TRANSPORT_E_READ_ERROR	= 703,
	UPNP_TRANSPORT_E_PLAY_FORMAT_NS	= 704,
	UPNP_TRANSPORT_E_TRANSPORT_LOCKED	= 705,
	UPNP_TRANSPORT_E_WRITE_ERROR	= 706,
	UPNP_TRANSPORT_E_REC_MEDIA_WP	= 707,
	UPNP_TRANSPORT_E_REC_FORMAT_NS	= 708,
	UPNP_TRANSPORT_E_REC_MEDIA_FULL	= 709,
	UPNP_TRANSPORT_E_SEEKMODE_NS	= 710,
	UPNP_TRANSPORT_E_ILL_SEEKTARGET	= 711,
	UPNP_TRANSPORT_E_PLAYMODE_NS	= 712,
	UPNP_TRANSPORT_E_RECQUAL_NS	= 713,
	UPNP_TRANSPORT_E_ILLEGAL_MIME	= 714,
	UPNP_TRANSPORT_E_CONTENT_BUSY	= 715,
	UPNP_TRANSPORT_E_RES_NOT_FOUND	= 716,
	UPNP_TRANSPORT_E_PLAYSPEED_NS	= 717,
	UPNP_TRANSPORT_E_INVALID_IID	= 718,
};

static const char kZeroTime[] = "0:00:00";

enum transport_state {
	TRANSPORT_STOPPED,
	TRANSPORT_PLAYING,
	TRANSPORT_TRANSITIONING,	/* optional */
	TRANSPORT_PAUSED_PLAYBACK,	/* optional */
	TRANSPORT_PAUSED_RECORDING,	/* optional */
	TRANSPORT_RECORDING,	/* optional */
	TRANSPORT_NO_MEDIA_PRESENT	/* optional */
};

static const char *transport_states[] = {
	"STOPPED",
	"PLAYING",
	"TRANSITIONING",
	"PAUSED_PLAYBACK",
	"PAUSED_RECORDING",
	"RECORDING",
	"NO_MEDIA_PRESENT",
	NULL
};
static const char *transport_stati[] = {
	"OK",
	"ERROR_OCCURRED",
	" vendor-defined ",
	NULL
};
static const char *media[] = {
	"UNKNOWN",
	"DV",
	"MINI-DV",
	"VHS",
	"W-VHS",
	"S-VHS",
	"D-VHS",
	"VHSC",
	"VIDEO8",
	"HI8",
	"CD-ROM",
	"CD-DA",
	"CD-R",
	"CD-RW",
	"VIDEO-CD",
	"SACD",
	"MD-AUDIO",
	"MD-PICTURE",
	"DVD-ROM",
	"DVD-VIDEO",
	"DVD-R",
	"DVD+RW",
	"DVD-RW",
	"DVD-RAM",
	"DVD-AUDIO",
	"DAT",
	"LD",
	"HDD",
	"MICRO-MV",
	"NETWORK",
	"NONE",
	"NOT_IMPLEMENTED",
	" vendor-defined ",
	NULL
};

static const char *playmodi[] = {
    "NORMAL",
    "REPEAT_ONE",
    "REPEAT_ALL",
    "SHUFFLE",
    "RANDOM",
    NULL
};

static const char *playspeeds[] = {
	"1",
	" vendor-defined ",
	NULL
};

static const char *rec_write_stati[] = {
	"WRITABLE",
	"PROTECTED",
	"NOT_WRITABLE",
	"UNKNOWN",
	"NOT_IMPLEMENTED",
	NULL
};

static const char *rec_quality_modi[] = {
	"0:EP",
	"1:LP",
	"2:SP",
	"0:BASIC",
	"1:MEDIUM",
	"2:HIGH",
	"NOT_IMPLEMENTED",
	" vendor-defined ",
	NULL
};

static const char *aat_seekmodi[] = {
	"ABS_TIME",
	"REL_TIME",
	"ABS_COUNT",
	"REL_COUNT",
	"TRACK_NR",
	"CHANNEL_FREQ",
	"TAPE-INDEX",
	"FRAME",
	NULL
};

static struct param_range track_range = {
	0,
	4294967295LL,
	1
};

static struct param_range track_nr_range = {
	0,
	4294967295LL,
	0
};

typedef enum {
	TRANSPORT_VAR_TRANSPORT_STATUS,
	TRANSPORT_VAR_NEXT_AV_URI,
	TRANSPORT_VAR_NEXT_AV_URI_META,
	TRANSPORT_VAR_CUR_TRACK_META,
	TRANSPORT_VAR_REL_CTR_POS,
	TRANSPORT_VAR_AAT_INSTANCE_ID,
	TRANSPORT_VAR_AAT_SEEK_TARGET,
	TRANSPORT_VAR_PLAY_MEDIUM,
	TRANSPORT_VAR_REL_TIME_POS,
	TRANSPORT_VAR_REC_MEDIA,
	TRANSPORT_VAR_CUR_PLAY_MODE,
	TRANSPORT_VAR_TRANSPORT_PLAY_SPEED,
	TRANSPORT_VAR_PLAY_MEDIA,
	TRANSPORT_VAR_ABS_TIME_POS,
	TRANSPORT_VAR_CUR_TRACK,
	TRANSPORT_VAR_CUR_TRACK_URI,
	TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS,
	TRANSPORT_VAR_NR_TRACKS,
	TRANSPORT_VAR_AV_URI,
	TRANSPORT_VAR_ABS_CTR_POS,
	TRANSPORT_VAR_CUR_REC_QUAL_MODE,
	TRANSPORT_VAR_CUR_MEDIA_DUR,
	TRANSPORT_VAR_AAT_SEEK_MODE,
	TRANSPORT_VAR_AV_URI_META,
	TRANSPORT_VAR_REC_MEDIUM,
	TRANSPORT_VAR_REC_MEDIUM_WR_STATUS,
	TRANSPORT_VAR_LAST_CHANGE,
	TRANSPORT_VAR_CUR_TRACK_DUR,
	TRANSPORT_VAR_TRANSPORT_STATE,
	TRANSPORT_VAR_POS_REC_QUAL_MODE,
    TRANSPORT_VAR_X_PENDING_COUNT,
    TRANSPORT_VAR_X_PLAYLIST_POSITION,
    TRANSPORT_VAR_X_PLAYLIST_LENGTH,
    TRANSPORT_VAR_X_PLAYLIST_REVISION,
    TRANSPORT_VAR_AAT_X_PLAYLIST_DOCUMENT,
    TRANSPORT_VAR_AAT_X_PLAYLIST_INDEX,
    TRANSPORT_VAR_X_STATE_REVISION,
	TRANSPORT_VAR_COUNT
} transport_variable_t;

static struct argument arguments_setavtransporturi[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "CurrentURI", PARAM_DIR_IN, TRANSPORT_VAR_AV_URI },
        { "CurrentURIMetaData", PARAM_DIR_IN, TRANSPORT_VAR_AV_URI_META },
        { NULL }
};

static struct argument arguments_setnextavtransporturi[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "NextURI", PARAM_DIR_IN, TRANSPORT_VAR_NEXT_AV_URI },
        { "NextURIMetaData", PARAM_DIR_IN, TRANSPORT_VAR_NEXT_AV_URI_META },
        { NULL }
};

static struct argument arguments_getmediainfo[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "NrTracks", PARAM_DIR_OUT, TRANSPORT_VAR_NR_TRACKS },
        { "MediaDuration", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_MEDIA_DUR },
        { "CurrentURI", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI },
        { "CurrentURIMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI_META },
        { "NextURI", PARAM_DIR_OUT, TRANSPORT_VAR_NEXT_AV_URI },
        { "NextURIMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_NEXT_AV_URI_META },
        { "PlayMedium", PARAM_DIR_OUT, TRANSPORT_VAR_PLAY_MEDIUM },
        { "RecordMedium", PARAM_DIR_OUT, TRANSPORT_VAR_REC_MEDIUM },
        { "WriteStatus", PARAM_DIR_OUT, TRANSPORT_VAR_REC_MEDIUM_WR_STATUS },
        { NULL }
};

static struct argument arguments_gettransportinfo[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "CurrentTransportState", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_STATE },
        { "CurrentTransportStatus", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_STATUS },
        { "CurrentSpeed", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_PLAY_SPEED },
        { NULL }
};

static struct argument arguments_getpositioninfo[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "Track", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK },
        { "TrackDuration", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_DUR },
        { "TrackMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_META },
        { "TrackURI", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_URI },
        { "RelTime", PARAM_DIR_OUT, TRANSPORT_VAR_REL_TIME_POS },
        { "AbsTime", PARAM_DIR_OUT, TRANSPORT_VAR_ABS_TIME_POS },
        { "RelCount", PARAM_DIR_OUT, TRANSPORT_VAR_REL_CTR_POS },
        { "AbsCount", PARAM_DIR_OUT, TRANSPORT_VAR_ABS_CTR_POS },
        { NULL }
};

static struct argument arguments_getdevicecapabilities[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "PlayMedia", PARAM_DIR_OUT, TRANSPORT_VAR_PLAY_MEDIA },
        { "RecMedia", PARAM_DIR_OUT, TRANSPORT_VAR_REC_MEDIA },
        { "RecQualityModes", PARAM_DIR_OUT, TRANSPORT_VAR_POS_REC_QUAL_MODE },
	{ NULL }
};

static struct argument arguments_gettransportsettings[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "PlayMode", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_PLAY_MODE },
        { "RecQualityMode", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_REC_QUAL_MODE },
	{ NULL }
};

static struct argument arguments_stop[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
	{ NULL }
};
static struct argument arguments_play[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "Speed", PARAM_DIR_IN, TRANSPORT_VAR_TRANSPORT_PLAY_SPEED },
	{ NULL }
};
static struct argument arguments_pause[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
	{ NULL }
};
//static struct argument arguments_record[] = {
//        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
//	{ NULL }
//};

static struct argument arguments_seek[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "Unit", PARAM_DIR_IN, TRANSPORT_VAR_AAT_SEEK_MODE },
        { "Target", PARAM_DIR_IN, TRANSPORT_VAR_AAT_SEEK_TARGET },
	{ NULL }
};
static struct argument arguments_next[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { NULL }
};
static struct argument arguments_previous[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { NULL }
};

static struct argument arguments_setplaymode[] = {
    { "InstanceID", PARAM_DIR_IN,
      TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "NewPlayMode", PARAM_DIR_IN,
      TRANSPORT_VAR_CUR_PLAY_MODE },
    { NULL }
};
//static struct argument arguments_setrecordqualitymode[] = {
//        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
//        { "NewRecordQualityMode", PARAM_DIR_IN, TRANSPORT_VAR_CUR_REC_QUAL_MODE },
//	{ NULL }
//};
static struct argument arguments_getcurrenttransportactions[] = {
        { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
        { "Actions", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS },
	{ NULL }
};


/* Projection Renderer vendor extensions. */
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

static struct argument arguments_x_get_playlist_position[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "Position", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_POSITION },
    { "TotalCount", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_LENGTH },
    { NULL }
};

static struct argument arguments_x_get_playlist[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "Revision", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_REVISION },
    { "Playlist", PARAM_DIR_OUT, TRANSPORT_VAR_AAT_X_PLAYLIST_DOCUMENT },
    { NULL }
};
static struct argument arguments_x_get_playlist_entry[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "Index", PARAM_DIR_IN, TRANSPORT_VAR_AAT_X_PLAYLIST_INDEX },
    { "Revision", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_REVISION },
    { "URI", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI },
    { "URIMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI_META },
    { NULL }
};
static struct argument arguments_x_get_playback_history[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "Revision", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_REVISION },
    { "History", PARAM_DIR_OUT, TRANSPORT_VAR_AAT_X_PLAYLIST_DOCUMENT },
    { NULL }
};

/* All output fields are sampled together under the transport lock. */
static struct argument arguments_x_get_current_media[] = {
    { "InstanceID", PARAM_DIR_IN, TRANSPORT_VAR_AAT_INSTANCE_ID },
    { "StateRevision", PARAM_DIR_OUT, TRANSPORT_VAR_X_STATE_REVISION },
    { "PlaylistRevision", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_REVISION },
    { "CurrentTransportState", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_STATE },
    { "CurrentTransportStatus", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_STATUS },
    { "CurrentSpeed", PARAM_DIR_OUT, TRANSPORT_VAR_TRANSPORT_PLAY_SPEED },
    { "PlayMode", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_PLAY_MODE },
    { "CurrentURI", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI },
    { "CurrentURIMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_AV_URI_META },
    { "TrackURI", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_URI },
    { "TrackMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_META },
    { "NrTracks", PARAM_DIR_OUT, TRANSPORT_VAR_NR_TRACKS },
    { "Track", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK },
    { "MediaDuration", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_MEDIA_DUR },
    { "TrackDuration", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRACK_DUR },
    { "RelTime", PARAM_DIR_OUT, TRANSPORT_VAR_REL_TIME_POS },
    { "NextURI", PARAM_DIR_OUT, TRANSPORT_VAR_NEXT_AV_URI },
    { "NextURIMetaData", PARAM_DIR_OUT, TRANSPORT_VAR_NEXT_AV_URI_META },
    { "Position", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_POSITION },
    { "TotalCount", PARAM_DIR_OUT, TRANSPORT_VAR_X_PLAYLIST_LENGTH },
    { "PendingCount", PARAM_DIR_OUT, TRANSPORT_VAR_X_PENDING_COUNT },
    { "Actions", PARAM_DIR_OUT, TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS },
    { NULL }
};

static struct argument *argument_list[] = {
	[TRANSPORT_CMD_GETCURRENTTRANSPORTACTIONS] = arguments_getcurrenttransportactions,
	[TRANSPORT_CMD_GETDEVICECAPABILITIES] =     arguments_getdevicecapabilities,
	[TRANSPORT_CMD_GETMEDIAINFO] =              arguments_getmediainfo,
	[TRANSPORT_CMD_GETPOSITIONINFO] =           arguments_getpositioninfo,
	[TRANSPORT_CMD_GETTRANSPORTINFO] =          arguments_gettransportinfo,
	[TRANSPORT_CMD_GETTRANSPORTSETTINGS] =      arguments_gettransportsettings,
	[TRANSPORT_CMD_PAUSE] =                     arguments_pause,
	[TRANSPORT_CMD_PLAY] =                      arguments_play,
	[TRANSPORT_CMD_SEEK] =                      arguments_seek,
	[TRANSPORT_CMD_SETAVTRANSPORTURI] =         arguments_setavtransporturi,
	[TRANSPORT_CMD_STOP] =                      arguments_stop,

	[TRANSPORT_CMD_SETNEXTAVTRANSPORTURI] =     arguments_setnextavtransporturi,

	//[TRANSPORT_CMD_RECORD] =                    arguments_record,
	[TRANSPORT_CMD_NEXT] =                      arguments_next,
	[TRANSPORT_CMD_PREVIOUS] =                  arguments_previous,
	[TRANSPORT_CMD_SETPLAYMODE] = arguments_setplaymode,
	//[TRANSPORT_CMD_SETRECORDQUALITYMODE] =      arguments_setrecordqualitymode,
    [TRANSPORT_CMD_X_APPEND_PLAYLIST_URI] = arguments_x_append_playlist_uri,
    [TRANSPORT_CMD_X_CLEAR_PLAYLIST] = arguments_x_clear_playlist,
    [TRANSPORT_CMD_X_GET_PLAYLIST_INFO] = arguments_x_get_playlist_info,
    [TRANSPORT_CMD_X_GET_PLAYLIST_POSITION] = arguments_x_get_playlist_position,
    [TRANSPORT_CMD_X_GET_PLAYLIST] = arguments_x_get_playlist,
    [TRANSPORT_CMD_X_GET_PLAYLIST_ENTRY] = arguments_x_get_playlist_entry,
    [TRANSPORT_CMD_X_GET_PLAYBACK_HISTORY] = arguments_x_get_playback_history,
    [TRANSPORT_CMD_X_GET_CURRENT_MEDIA] = arguments_x_get_current_media,
	[TRANSPORT_CMD_COUNT] =	NULL
};


// Our 'instance' variables.
static enum transport_state transport_state_ = TRANSPORT_NO_MEDIA_PRESENT;
static variable_container_t *state_variables_ = NULL;

/* protects transport_values, and service-specific state */

static pthread_mutex_t transport_mutex;
/* One invalidation token per locked state mutation, not per playback tick. */
static guint64 projection_state_revision_;
static int projection_state_dirty_;

static void service_lock(void)
{
	pthread_mutex_lock(&transport_mutex);

	struct upnp_last_change_collector *
		collector = upnp_transport_get_service()->last_change;
	if (collector) {
		UPnPLastChangeCollector_start(collector);
	}
}

static void service_unlock(void)
{
    if (projection_state_dirty_) {
        char revision[32];
        ++projection_state_revision_;
        g_snprintf(revision, sizeof(revision), "%" G_GUINT64_FORMAT,
                   projection_state_revision_);
        projection_state_dirty_ = 0;
        VariableContainer_change(state_variables_, TRANSPORT_VAR_X_STATE_REVISION,
                                 revision);
    }
	struct upnp_last_change_collector *
		collector = upnp_transport_get_service()->last_change;
	if (collector) {
		UPnPLastChangeCollector_finish(collector);
	}
	pthread_mutex_unlock(&transport_mutex);
}

static char has_instance_id(struct action_event *event)
{
	const char *const value = upnp_get_string(event, "InstanceID");
	if (value == NULL) {
		upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS,
			       "Missing InstanceID");
	}
	return value != NULL;
}

/* Preserve the advertised output order and return one coherent response.
 * upnp_add_response copies each value into the SOAP result before unlocking. */
static int transport_get_outputs(struct action_event *event,
                                 const struct argument *args) {
    int rc = 0;
    service_lock();
    for (; args->name && rc == 0; ++args) {
        if (args->direction == PARAM_DIR_OUT)
            rc = upnp_add_response(event, args->name,
                VariableContainer_get(state_variables_, args->statevar, NULL));
    }
    service_unlock();
    return rc;
}

static int get_media_info(struct action_event *event)
{
    if (!has_instance_id(event)) return -1;
    return transport_get_outputs(event, arguments_getmediainfo);
}

// Replace given variable without sending an state-change event.
static int replace_var(transport_variable_t varnum, const char *new_value) {
    int changed = VariableContainer_change(state_variables_, varnum, new_value);
    if (changed) {
        switch (varnum) {
        case TRANSPORT_VAR_TRANSPORT_STATE:
        case TRANSPORT_VAR_TRANSPORT_STATUS:
        case TRANSPORT_VAR_TRANSPORT_PLAY_SPEED:
        case TRANSPORT_VAR_CUR_PLAY_MODE:
        case TRANSPORT_VAR_AV_URI:
        case TRANSPORT_VAR_AV_URI_META:
        case TRANSPORT_VAR_CUR_TRACK_URI:
        case TRANSPORT_VAR_CUR_TRACK_META:
        case TRANSPORT_VAR_CUR_TRACK_DUR:
        case TRANSPORT_VAR_CUR_MEDIA_DUR:
        case TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS:
        case TRANSPORT_VAR_X_PLAYLIST_REVISION:
            projection_state_dirty_ = 1;
            break;
        default:
            break;
        }
    }
    return changed;
}

static const char *get_var(transport_variable_t varnum) {
	return VariableContainer_get(state_variables_, varnum, NULL);
}

/* All playlist access occurs under service_lock(). Entries are owned by
 * the session, including previously played entries. Standard NextURI is
 * a separate replaceable slot until selected; reserve capacity for it. */
#define PROJECTION_MAX_ENTRIES PLAYLIST_ORDER_CAPACITY
#define PROJECTION_MAX_URI_BYTES 4096
#define PROJECTION_MAX_META_BYTES 65536

struct projection_playlist_entry {
    char *uri;
    char *meta;
};

static struct projection_playlist_entry projection_entries_[PROJECTION_MAX_ENTRIES];
/* Payload array follows canonical order; effective order contains stable IDs. */
static struct playlist_order projection_order_ = { .next_id = 1 };
#define projection_length_ (projection_order_.count)
#define projection_index_ (projection_order_.position)

static unsigned projection_original_index(unsigned index) {
    assert(index < projection_length_);
    playlist_entry_id id = projection_order_.effective[index];
    for (unsigned i = 0; i < projection_length_; ++i)
        if (projection_order_.canonical[i] == id) return i;
    g_assert_not_reached();
}

static struct projection_playlist_entry *projection_entry(unsigned index) {
    return &projection_entries_[projection_original_index(index)];
}

static unsigned projection_draw(void *context, unsigned upper) {
    (void)context;
    return (unsigned)g_random_int_range(0, (gint32)upper);
}
static guint64 projection_revision_; /* per service lifetime; zero at startup */

static void projection_refresh_actions(void);

static unsigned projection_pending_count(void) {
    return projection_length_ ? projection_length_ - projection_index_ - 1 : 0;
}

static int projection_has_standard_next(void) {
    return *get_var(TRANSPORT_VAR_NEXT_AV_URI) != '\0';
}

/* Called once per logical playlist mutation, while holding service_lock().
 * The revision is a decimal string to avoid UPnP ui4 truncation. */
static void projection_bump_revision(void) {
    char revision[32];
    ++projection_revision_;
    g_snprintf(revision, sizeof(revision), "%" G_GUINT64_FORMAT, projection_revision_);
    replace_var(TRANSPORT_VAR_X_PLAYLIST_REVISION, revision);
}

static void projection_update_counts(void) {
    char count[24];
    g_snprintf(count, sizeof(count), "%u", projection_pending_count());
    replace_var(TRANSPORT_VAR_X_PENDING_COUNT, count);
    g_snprintf(count, sizeof(count), "%u", projection_length_ ? projection_index_ + 1 : 0);
    replace_var(TRANSPORT_VAR_X_PLAYLIST_POSITION, count);
    g_snprintf(count, sizeof(count), "%u", projection_length_);
    replace_var(TRANSPORT_VAR_X_PLAYLIST_LENGTH, count);
    projection_refresh_actions();
}

static void projection_free_entry(struct projection_playlist_entry *entry) {
    g_free(entry->uri);
    g_free(entry->meta);
    entry->uri = NULL;
    entry->meta = NULL;
}

static void projection_append_entry(const char *uri, const char *meta) {
    assert(projection_length_ < PROJECTION_MAX_ENTRIES);
    unsigned at = projection_length_;
    playlist_entry_id id = playlist_order_append(&projection_order_,
        projection_has_standard_next(), projection_draw, NULL);
    g_assert(id != PLAYLIST_NO_ENTRY);
    struct projection_playlist_entry *entry = &projection_entries_[at];
    entry->uri = g_strdup(uri);
    entry->meta = g_strdup(meta);
}

/* X_ClearPlaylist clears forward entries only; history/current and the
 * independent standard NextURI slot remain available. */
static void projection_clear_playlist(void) {
    struct playlist_order before = projection_order_;
    unsigned removed = playlist_order_clear_pending(&projection_order_);
    unsigned out = 0;
    for (unsigned i = 0; i < before.count; ++i) {
        if (out < projection_length_ &&
            before.canonical[i] == projection_order_.canonical[out]) {
            if (out != i) {
                projection_entries_[out] = projection_entries_[i];
                memset(&projection_entries_[i], 0, sizeof(projection_entries_[i]));
            }
            ++out;
        } else {
            projection_free_entry(&projection_entries_[i]);
        }
    }
    assert(out == projection_length_);
    projection_update_counts();
    if (removed) projection_bump_revision();
}

static void projection_clear_session(void) {
    for (unsigned i = 0; i < projection_length_; ++i)
        projection_free_entry(&projection_entries_[i]);
    bool shuffled = projection_order_.shuffled;
    playlist_order_init(&projection_order_);
    projection_order_.shuffled = shuffled;
    replace_var(TRANSPORT_VAR_NEXT_AV_URI, "");
    replace_var(TRANSPORT_VAR_NEXT_AV_URI_META, "");
    projection_update_counts();
}

/* Non-destructive lookup: borrowed pointers valid only under service_lock.
 * A future preloader must copy the URI/meta and validate the selection at
 * commit time. Neither this lookup nor repeat-one consumes an entry. */
struct projection_selection {
    const char *uri;
    const char *meta;
    unsigned index;
    int standard_slot;
    int forward_wrap;
    int random_cycle;
};

static int projection_repeat_all(void) {
    return strcmp(get_var(TRANSPORT_VAR_CUR_PLAY_MODE), "REPEAT_ALL") == 0;
}

static int projection_random(void) {
    return strcmp(get_var(TRANSPORT_VAR_CUR_PLAY_MODE), "RANDOM") == 0;
}

static int projection_peek_next(struct projection_selection *selection) {
    if (!projection_length_) return 0;
    if (projection_has_standard_next()) {
        *selection = (struct projection_selection) {
            get_var(TRANSPORT_VAR_NEXT_AV_URI),
            get_var(TRANSPORT_VAR_NEXT_AV_URI_META), projection_index_ + 1, 1, 0, 0
        };
        return 1;
    }
    unsigned index;
    if (projection_pending_count())
        index = projection_index_ + 1;
    else if (projection_random() && projection_length_ > 1) {
        /* A boundary peek advertises availability only. No random draw,
         * selection or permutation mutation occurs until output_stop succeeds. */
        *selection = (struct projection_selection) { .random_cycle = 1 };
        return 1;
    } else if (projection_repeat_all() && projection_length_ > 1)
        index = 0;
    else
        return 0;
    *selection = (struct projection_selection) {
        projection_entry(index)->uri, projection_entry(index)->meta, index, 0, index == 0, 0
    };
    return 1;
}

static int projection_peek_previous(struct projection_selection *selection) {
    if (!projection_length_) return 0;
    unsigned index;
    if (projection_index_)
        index = projection_index_ - 1;
    else if (projection_repeat_all() && projection_length_ > 1)
        index = projection_length_ - 1;
    else
        return 0;
    *selection = (struct projection_selection) {
        projection_entry(index)->uri, projection_entry(index)->meta, index, 0, 0, 0
    };
    return 1;
}

/* Called after output_stop succeeds. A consumed standard slot is inserted
 * into the session, so Previous and Next can revisit it like any other item. */
static void projection_commit_selection(const struct projection_selection *selection) {
    if (selection->standard_slot) {
        assert(projection_length_ < PROJECTION_MAX_ENTRIES);
        assert(selection->index == projection_index_ + 1);
        unsigned index = projection_original_index(projection_index_) + 1;
        unsigned old_count = projection_length_;
        char *uri = g_strdup(selection->uri);
        char *meta = g_strdup(selection->meta);
        playlist_entry_id id = playlist_order_insert_next(&projection_order_);
        g_assert(id != PLAYLIST_NO_ENTRY);
        memmove(&projection_entries_[index + 1], &projection_entries_[index],
                (old_count - index) * sizeof(projection_entries_[0]));
        projection_entries_[index].uri = uri;
        projection_entries_[index].meta = meta;
        replace_var(TRANSPORT_VAR_NEXT_AV_URI, "");
        replace_var(TRANSPORT_VAR_NEXT_AV_URI_META, "");
    } else if (selection->random_cycle) {
        bool changed = playlist_order_random_cycle(&projection_order_, projection_draw, NULL);
        g_assert(changed);
        Log_info("transport", "RANDOM: New shuffled cycle");
    } else {
        /* Non-shuffle repeat-all may wrap in either direction; a forward
         * cycle resets the traversed frontier, Previous preserves it. */
        if (selection->forward_wrap)
            projection_order_.frontier = 0;
        projection_index_ = selection->index;
        if (projection_index_ > projection_order_.frontier)
            projection_order_.frontier = projection_index_;
    }
    projection_update_counts();
    projection_bump_revision();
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
    } else if (projection_length_ + projection_has_standard_next() >= PROJECTION_MAX_ENTRIES) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA, "Playlist capacity exceeded");
        rc = -1;
    } else {
        projection_append_entry(uri, meta);
        projection_update_counts();
        projection_bump_revision();
        Log_info("transport", "PLAYLIST: Appended; pending=%u",
                 projection_pending_count());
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

static int x_get_playlist_position(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    service_lock();
    int rc = upnp_add_response(event, "Position", get_var(TRANSPORT_VAR_X_PLAYLIST_POSITION));
    if (rc == 0)
        rc = upnp_add_response(event, "TotalCount", get_var(TRANSPORT_VAR_X_PLAYLIST_LENGTH));
    service_unlock();
    return rc;
}

/* Full documents are deliberately capped before SOAP serialization, to avoid
 * unbounded allocation on the appliance. For larger sessions clients can
 * read individual entries and compare the revision on every response. */
#define PROJECTION_MAX_REPORT_BYTES (4u * 1024u * 1024u)

static void projection_report_value(GString *doc, const char *name, const char *value) {
    char *escaped = g_markup_escape_text(value, -1);
    g_string_append_printf(doc, "<%s>%s</%s>", name, escaped, name);
    g_free(escaped);
}

static void projection_report_entry(GString *doc, unsigned index) {
    const struct projection_playlist_entry *entry = projection_entry(index);
    const char *role = index < projection_index_ ? "history" :
                       index == projection_index_ ? "current" : "pending";
    g_string_append_printf(doc,
        "<Entry index=\"%u\" role=\"%s\" id=\"%" G_GUINT64_FORMAT "\" originalIndex=\"%u\">",
        index + 1, role, (guint64)projection_order_.effective[index],
        projection_original_index(index) + 1);
    projection_report_value(doc, "URI", entry->uri);
    projection_report_value(doc, "URIMetaData", entry->meta);
    g_string_append(doc, "</Entry>");
}

/* A report holds one coherent snapshot of the stored session, not live
 * stream metadata or an audit of actual playback. Never call the locking
 * upnp_append_variable helper while holding the transport mutex. */
static int projection_report(struct action_event *event, int history_only) {
    if (!projection_validate_instance(event)) return -1;
    service_lock();
    const char *root = history_only ? "History" : "Playlist";
    const char *revision = get_var(TRANSPORT_VAR_X_PLAYLIST_REVISION);
    GString *doc = g_string_new(NULL);
    unsigned position = projection_length_ ? projection_index_ + 1 : 0;
    unsigned history = projection_length_ ? projection_index_ : 0;
    g_string_append_printf(doc,
        "<%s version=\"1\" revision=\"%s\" position=\"%u\" totalCount=\"%u\" pendingCount=\"%u\" historyCount=\"%u\">",
        root, revision, position, projection_length_, projection_pending_count(), history);
    if (!history_only) {
        g_string_append(doc, "<StandardNext>");
        projection_report_value(doc, "URI", get_var(TRANSPORT_VAR_NEXT_AV_URI));
        projection_report_value(doc, "URIMetaData", get_var(TRANSPORT_VAR_NEXT_AV_URI_META));
        g_string_append(doc, "</StandardNext>");
    }
    unsigned count = history_only ? history : projection_length_;
    for (unsigned i = 0; i < count && doc->len <= PROJECTION_MAX_REPORT_BYTES; ++i)
        projection_report_entry(doc, i);
    g_string_append_printf(doc, "</%s>", root);
    int rc = -1;
    if (doc->len > PROJECTION_MAX_REPORT_BYTES) {
        upnp_set_error(event, 501, "Playlist report too large; use X_GetPlaylistEntry");
    } else {
        rc = upnp_add_response(event, "Revision", revision);
        if (rc == 0) rc = upnp_add_response(event, root, doc->str);
    }
    g_string_free(doc, TRUE);
    service_unlock();
    return rc;
}

static int x_get_playlist(struct action_event *event) {
    return projection_report(event, 0);
}

static int x_get_playback_history(struct action_event *event) {
    return projection_report(event, 1);
}

static int x_get_current_media(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    return transport_get_outputs(event, arguments_x_get_current_media);
}

static int x_get_playlist_entry(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    const char *arg = upnp_get_string(event, "Index");
    if (!arg || !*arg || strlen(arg) > 10 || strspn(arg, "0123456789") != strlen(arg)) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Invalid playlist index");
        return -1;
    }
    guint64 index = g_ascii_strtoull(arg, NULL, 10);
    service_lock();
    int rc = -1;
    if (index == 0 || index > projection_length_) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Playlist index out of range");
    } else {
        const struct projection_playlist_entry *entry = projection_entry((unsigned)index - 1);
        rc = upnp_add_response(event, "Revision", get_var(TRANSPORT_VAR_X_PLAYLIST_REVISION));
        if (rc == 0) rc = upnp_add_response(event, "URI", entry->uri);
        if (rc == 0) rc = upnp_add_response(event, "URIMetaData", entry->meta);
    }
    service_unlock();
    return rc;
}

// Transport uri always comes in uri/meta pairs. Set these and also the related
// track uri/meta variables.
// Returns 1, if this meta-data likely needs to be updated while the stream
// is playing (e.g. radio broadcast).
static int replace_transport_uri_and_meta(const char *uri, const char *meta) {
	replace_var(TRANSPORT_VAR_AV_URI, uri);
	replace_var(TRANSPORT_VAR_AV_URI_META, meta);

	// This influences as well the tracks. If there is a non-empty URI,
	// we have exactly one track.
	const char *tracks = (uri != NULL && strlen(uri) > 0) ? "1" : "0";
	replace_var(TRANSPORT_VAR_NR_TRACKS, tracks);

	// We only really want to send back meta data if we didn't get anything
	// useful or if this is an audio item.
	const int requires_stream_meta_callback = (strlen(meta) == 0)
		|| strstr(meta, "object.item.audioItem");
	return requires_stream_meta_callback;
}

// Similar to replace_transport_uri_and_meta() above, but current values.
static void replace_current_uri_and_meta(const char *uri, const char *meta){
	const char *tracks = (uri != NULL && strlen(uri) > 0) ? "1" : "0";
	replace_var(TRANSPORT_VAR_CUR_TRACK, tracks);
	replace_var(TRANSPORT_VAR_CUR_TRACK_URI, uri);
	replace_var(TRANSPORT_VAR_CUR_TRACK_META, meta);
}

static void projection_refresh_actions(void) {
	const char *available_actions = NULL;
	switch (transport_state_) {
	case TRANSPORT_STOPPED:
		available_actions = "PLAY";
		break;
	case TRANSPORT_NO_MEDIA_PRESENT:
		available_actions = "";
		break;
	case TRANSPORT_PLAYING:
		available_actions = "PAUSE,STOP,SEEK";
		break;
	case TRANSPORT_PAUSED_PLAYBACK:
		available_actions = "PLAY,STOP,SEEK";
		break;
	case TRANSPORT_TRANSITIONING:
	case TRANSPORT_PAUSED_RECORDING:
	case TRANSPORT_RECORDING:
		// We should not switch to this state.
		break;
	}
    if (available_actions) {
        char actions[96];
        struct projection_selection unused;
        int loaded = transport_state_ == TRANSPORT_STOPPED ||
                     transport_state_ == TRANSPORT_PLAYING ||
                     transport_state_ == TRANSPORT_PAUSED_PLAYBACK;
        g_snprintf(actions, sizeof(actions), "%s%s%s", available_actions,
                   loaded && projection_peek_next(&unused) ? ",NEXT" : "",
                   loaded && projection_peek_previous(&unused) ? ",PREVIOUS" : "");
        replace_var(TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS, actions);
    }
}

static void change_transport_state(enum transport_state new_state) {
    assert(new_state >= TRANSPORT_STOPPED && new_state <= TRANSPORT_NO_MEDIA_PRESENT);
    transport_state_ = new_state;
    replace_var(TRANSPORT_VAR_TRANSPORT_STATE, transport_states[new_state]);
    projection_refresh_actions();
}

/* Called with the transport mutex held and output already stopped. */
static void projection_reset_times(void) {
    replace_var(TRANSPORT_VAR_CUR_TRACK_DUR, kZeroTime);
    replace_var(TRANSPORT_VAR_CUR_MEDIA_DUR, kZeroTime);
    replace_var(TRANSPORT_VAR_REL_TIME_POS, kZeroTime);
}

static void projection_unload_media(void) {
    const int changed = projection_length_ != 0 || projection_has_standard_next();
    projection_clear_session();
    if (changed) projection_bump_revision();
    output_set_uri("", NULL);
    replace_transport_uri_and_meta("", "");
    replace_current_uri_and_meta("", "");
    projection_reset_times();
    change_transport_state(TRANSPORT_NO_MEDIA_PRESENT);
    Log_info("transport", "MEDIA: Unloaded; idle");
}

// Callback from our output if the song meta data changed.
static void update_meta_from_stream(const struct SongMetaData *meta) {
	if (meta->title == NULL || strlen(meta->title) == 0) {
		return;
	}
	service_lock();
    if (transport_state_ != TRANSPORT_PLAYING &&
        transport_state_ != TRANSPORT_PAUSED_PLAYBACK) {
        service_unlock();
        return;
    }
	const char *original_xml = get_var(TRANSPORT_VAR_AV_URI_META);
	char *didl = SongMetaData_to_DIDL(meta, original_xml);
	replace_var(TRANSPORT_VAR_AV_URI_META, didl);
	replace_var(TRANSPORT_VAR_CUR_TRACK_META, didl);
	service_unlock();
	free(didl);
}

/* UPnP action handlers */

static int set_avtransport_uri(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    const char *uri = upnp_get_string(event, "CurrentURI");
    const char *meta = upnp_get_string(event, "CurrentURIMetaData");
    if (!uri || !meta || strlen(uri) > PROJECTION_MAX_URI_BYTES ||
        strlen(meta) > PROJECTION_MAX_META_BYTES) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Invalid URI or metadata");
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
        projection_clear_session();
        projection_append_entry(uri, meta);
        projection_update_counts();
        projection_bump_revision();
        int needs_meta = replace_transport_uri_and_meta(uri, meta);
        replace_current_uri_and_meta(uri, meta);
        projection_reset_times();
        output_set_uri(uri, needs_meta ? update_meta_from_stream : NULL);
        change_transport_state(TRANSPORT_STOPPED);
        Log_info("transport", "MEDIA: Loaded; stopped");
    }
    service_unlock();
    return 0;
}

static int set_next_avtransport_uri(struct action_event *event) {
    if (!projection_validate_instance(event)) return -1;
    const char *uri = upnp_get_string(event, "NextURI");
    const char *meta = upnp_get_string(event, "NextURIMetaData");
    if (!uri || !meta || strlen(uri) > PROJECTION_MAX_URI_BYTES ||
        strlen(meta) > PROJECTION_MAX_META_BYTES) {
        upnp_set_error(event, UPNP_SOAP_E_INVALID_ARGS, "Invalid next URI or metadata");
        return -1;
    }
    service_lock();
    if (*uri && !*get_var(TRANSPORT_VAR_AV_URI)) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA, "Load current media first");
        service_unlock();
        return -1;
    }
    if (*uri && projection_length_ >= PROJECTION_MAX_ENTRIES) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA, "Playlist capacity exceeded");
        service_unlock();
        return -1;
    }
    int changed = replace_var(TRANSPORT_VAR_NEXT_AV_URI, uri);
    changed |= replace_var(TRANSPORT_VAR_NEXT_AV_URI_META, *uri ? meta : "");
    projection_refresh_actions();
    if (changed) projection_bump_revision();
    service_unlock();
    return 0;
}

static int get_transport_info(struct action_event *event)
{
    if (!has_instance_id(event)) return -1;
    return transport_get_outputs(event, arguments_gettransportinfo);
}

static int get_current_transportactions(struct action_event *event)
{
    if (!has_instance_id(event)) return -1;
    return transport_get_outputs(event, arguments_getcurrenttransportactions);
}

static int get_transport_settings(struct action_event *event)
{
    if (!has_instance_id(event)) return -1;
    return transport_get_outputs(event, arguments_gettransportsettings);
}

static int set_play_mode(struct action_event *event)
{
    const char *instance =
        upnp_get_string(event, "InstanceID");

    if (instance == NULL) {
        upnp_set_error(
            event, UPNP_SOAP_E_INVALID_ARGS,
            "Missing InstanceID");
        return -1;
    }

    if (strcmp(instance, "0") != 0) {
        upnp_set_error(
            event, UPNP_TRANSPORT_E_INVALID_IID,
            "Invalid InstanceID");
        return -1;
    }

    const char *mode =
        upnp_get_string(event, "NewPlayMode");

    if (mode == NULL) {
        upnp_set_error(
            event, UPNP_SOAP_E_INVALID_ARGS,
            "Missing NewPlayMode");
        return -1;
    }

    if (strcmp(mode, "NORMAL") != 0 &&
        strcmp(mode, "REPEAT_ONE") != 0 &&
        strcmp(mode, "REPEAT_ALL") != 0 &&
        strcmp(mode, "SHUFFLE") != 0 &&
        strcmp(mode, "RANDOM") != 0) {
        upnp_set_error(
            event, UPNP_TRANSPORT_E_PLAYMODE_NS,
            "Unsupported play mode");
        return -1;
    }

    service_lock();

    replace_var(TRANSPORT_VAR_CUR_PLAY_MODE, mode);
    if (playlist_order_set_shuffle(&projection_order_,
                                  (strcmp(mode, "SHUFFLE") == 0 || strcmp(mode, "RANDOM") == 0),
                                  projection_draw, NULL))
        projection_bump_revision();
    projection_refresh_actions();

    Log_info("transport", "Play mode: %s", mode);

    service_unlock();

    return 0;
}

// Print UPnP formatted time into given buffer. time given in nanoseconds.
static int divide_leave_remainder(gint64 *val, gint64 divisor) {
	int result = *val / divisor;
	*val %= divisor;
	return result;
}
static void print_upnp_time(char *result, size_t size, gint64 t) {
	const gint64 one_sec = 1000000000LL;  // units are in nanoseconds.
	const int hour = divide_leave_remainder(&t, 3600LL * one_sec);
	const int minute = divide_leave_remainder(&t, 60LL * one_sec);
	const int second = divide_leave_remainder(&t, one_sec);
	snprintf(result, size, "%d:%02d:%02d", hour, minute, second);
}

static gint64 parse_upnp_time(const char *time_string) {
	int hour = 0;
	int minute = 0;
	int second = 0;
	sscanf(time_string, "%d:%02d:%02d", &hour, &minute, &second);
	const gint64 seconds = (hour * 3600 + minute * 60 + second);
	const gint64 one_sec_unit = 1000000000LL;
	return one_sec_unit * seconds;
}

// We constantly update the track time to event about it to our clients.
static void *thread_update_track_time(void *userdata) {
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
}

static int get_position_info(struct action_event *event)
{
    if (!has_instance_id(event)) return -1;
    return transport_get_outputs(event, arguments_getpositioninfo);
}

static int get_device_caps(struct action_event *event)
{
	if (!has_instance_id(event)) {
		return -1;
	}
	// TODO: implement ?
	return 0;
}

static int stop(struct action_event *event) {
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
}

static void inform_play_transition_from_output(enum PlayFeedback fb);

/* Common selection path for EOS and explicit navigation. Keep the existing
 * READY -> URI -> PLAYING pipeline lifecycle. Paused/stopped navigation
 * selects a new item without automatically playing it. */
static int projection_select_media(const struct projection_selection *selection,
                                   int start_playing) {
    if (output_stop() != 0) return -1;
    projection_commit_selection(selection);
    struct projection_playlist_entry *entry = projection_entry(projection_index_);
    output_set_uri(entry->uri, NULL);
    replace_transport_uri_and_meta(entry->uri, entry->meta);
    replace_current_uri_and_meta(entry->uri, entry->meta);
    projection_reset_times();
    if (start_playing) {
        if (output_play(&inform_play_transition_from_output) != 0) {
            if (output_stop() == 0) change_transport_state(TRANSPORT_STOPPED);
            else Log_error("transport", "NAVIGATION: Unable to release failed output");
            return -1;
        }
        change_transport_state(TRANSPORT_PLAYING);
    } else {
        change_transport_state(TRANSPORT_STOPPED);
    }
    Log_info("transport", "PLAYLIST: Selected; position=%u total=%u pending=%u",
             projection_index_ + 1, projection_length_, projection_pending_count());
    return 0;
}

static void inform_play_transition_from_output(enum PlayFeedback fb) {
	service_lock();
	switch (fb) {
	case PLAY_END_OF_STREAM: {
        /* A late EOS while paused, stopped or idle must not advance. */
        if (transport_state_ != TRANSPORT_PLAYING) break;

        /* Standard NextURI takes priority; repeat-one holds internal entries. */
        struct projection_selection next_selection;
        if (projection_peek_next(&next_selection) &&
            (next_selection.standard_slot ||
             strcmp(get_var(TRANSPORT_VAR_CUR_PLAY_MODE), "REPEAT_ONE") != 0)) {
            if (next_selection.random_cycle)
                Log_info("transport", "QUEUE: Starting randomized cycle");
            else
                Log_info("transport", "QUEUE: Advancing to %s", next_selection.uri);
            if (projection_select_media(&next_selection, 1) == 0) {
                Log_info("transport", "QUEUE: Next track accepted");
            } else {
                Log_error("transport", "QUEUE: Next track failed");
                if (output_stop() == 0) projection_unload_media();
                else Log_error("transport", "QUEUE: Unable to release output");
            }
            break;
        }

        const char *mode =
            get_var(TRANSPORT_VAR_CUR_PLAY_MODE);

        if (transport_state_ == TRANSPORT_PLAYING &&
            mode != NULL &&
            (strcmp(mode, "REPEAT_ONE") == 0 ||
             ((strcmp(mode, "REPEAT_ALL") == 0 || strcmp(mode, "RANDOM") == 0) &&
              projection_length_ == 1))) {

            Log_info("transport",
                     "%s: Seeking to beginning", mode);

            int repeated = (output_seek(0) == 0);

            if (!repeated) {
                Log_info("transport",
                         "%s: Restarting pipeline", mode);

                if (output_stop() == 0) {
                    repeated =
                        (output_play(
                            &inform_play_transition_from_output
                         ) == 0);
                }
            }

            if (repeated) {
                replace_var(
                    TRANSPORT_VAR_REL_TIME_POS,
                    kZeroTime);

                projection_state_dirty_ = 1; /* timeline discontinuity */
                Log_info("transport",
                         "%s: Restart accepted", mode);

                break;
            }

            Log_error("transport",
                      "%s: Restart failed", mode);
        }

        Log_info("gstreamer",
                 "EOS: Releasing video output");

        if (output_stop() != 0) {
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
        break;

    case PLAY_STARTED_NEXT_STREAM:
        /* The streaming-thread about-to-finish path was removed in v0.4.0a. */
        Log_error("transport", "Ignoring obsolete next-stream callback");
        break;

	}
	service_unlock();
}

/* Run manual navigation on the same main context as GStreamer EOS handling.
 * No service mutex is held while the SOAP worker waits. A queued EOS may
 * finish first; selection is evaluated when this request actually executes. */
struct projection_navigation_request {
    struct action_event *event;
    int forward;
    GMutex mutex;
    GCond cond;
    gboolean done;
    int result;
};

static int projection_navigate_locked(struct action_event *event, int forward) {
    struct projection_selection selection;
    if ((transport_state_ != TRANSPORT_PLAYING &&
         transport_state_ != TRANSPORT_PAUSED_PLAYBACK &&
         transport_state_ != TRANSPORT_STOPPED) ||
        !(forward ? projection_peek_next(&selection) : projection_peek_previous(&selection))) {
        upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA,
                       "No %s media available", forward ? "next" : "previous");
        return -1;
    }
    int start_playing = transport_state_ == TRANSPORT_PLAYING;
    if (projection_select_media(&selection, start_playing) != 0) {
        upnp_set_error(event, 501, "Unable to select media");
        return -1;
    }
    return 0;
}

static gboolean projection_navigation_dispatch(gpointer data) {
    struct projection_navigation_request *request = data;
    service_lock();
    int result = projection_navigate_locked(request->event, request->forward);
    service_unlock();
    g_mutex_lock(&request->mutex);
    request->result = result;
    request->done = TRUE;
    g_cond_signal(&request->cond);
    g_mutex_unlock(&request->mutex);
    return G_SOURCE_REMOVE;
}

static int projection_navigate(struct action_event *event, int forward) {
    if (!projection_validate_instance(event)) return -1;
    struct projection_navigation_request request = { .event = event, .forward = forward };
    g_mutex_init(&request.mutex);
    g_cond_init(&request.cond);
    /* invoke_full may execute inline: do not hold the request mutex here. */
    g_main_context_invoke_full(NULL, G_PRIORITY_DEFAULT_IDLE,
                               projection_navigation_dispatch, &request, NULL);
    g_mutex_lock(&request.mutex);
    while (!request.done) g_cond_wait(&request.cond, &request.mutex);
    int result = request.result;
    g_mutex_unlock(&request.mutex);
    g_cond_clear(&request.cond);
    g_mutex_clear(&request.mutex);
    return result;
}

static int next(struct action_event *event) { return projection_navigate(event, 1); }
static int previous(struct action_event *event) { return projection_navigate(event, 0); }

static int play(struct action_event *event)
{
	if (!has_instance_id(event)) {
		return -1;
	}

	int rc = 0;
	service_lock();
	switch (transport_state_) {
	case TRANSPORT_PLAYING:
		// Nothing to change.
		break;

	case TRANSPORT_STOPPED:
		// If we were stopped before, we start a new song now. So just
		// set the time to zero now; otherwise we will see the old
		// value of the previous song until it updates some fractions
		// of a second later.
		replace_var(TRANSPORT_VAR_REL_TIME_POS, kZeroTime);

		/* >>> fall through */

	case TRANSPORT_PAUSED_PLAYBACK:
		if (output_play(&inform_play_transition_from_output)) {
			upnp_set_error(event, 704, "Playing failed");
			rc = -1;
		} else {
			change_transport_state(TRANSPORT_PLAYING);
			const char *av_uri = get_var(TRANSPORT_VAR_AV_URI);
			const char *av_meta = get_var(TRANSPORT_VAR_AV_URI_META);
			replace_current_uri_and_meta(av_uri, av_meta);
		}
		break;

	case TRANSPORT_NO_MEDIA_PRESENT:
	case TRANSPORT_TRANSITIONING:
	case TRANSPORT_PAUSED_RECORDING:
	case TRANSPORT_RECORDING:
		/* action not allowed in these states - error 701 */
		upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA,
			       "Transition to PLAY not allowed; allowed=%s",
			       get_var(TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS));
		rc = -1;
		break;
	}
	service_unlock();

	return rc;
}

static int pause_stream(struct action_event *event)
{
	if (!has_instance_id(event)) {
		return -1;
	}

	int rc = 0;
	service_lock();
	switch (transport_state_) {
        case TRANSPORT_PAUSED_PLAYBACK:
		// Nothing to change.
		break;

	case TRANSPORT_PLAYING:
		if (output_pause()) {
			upnp_set_error(event, 704, "Pause failed");
			rc = -1;
		} else {
			change_transport_state(TRANSPORT_PAUSED_PLAYBACK);
		}
		break;

        default:
		/* action not allowed in these states - error 701 */
		upnp_set_error(event, UPNP_TRANSPORT_E_TRANSITION_NA,
			       "Transition to PAUSE not allowed; allowed=%s",
			       get_var(TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS));
		rc = -1;
        }
	service_unlock();

	return rc;
}

static int seek(struct action_event *event)
{
	if (!has_instance_id(event)) {
		return -1;
	}

	const char *unit = upnp_get_string(event, "Unit");
	if (strcmp(unit, "REL_TIME") == 0) {
		// This is the only thing we support right now.
		const char *target = upnp_get_string(event, "Target");
		gint64 nanos = parse_upnp_time(target);
		service_lock();
		if (output_seek(nanos) == 0) {
			// TODO(hzeller): Seeking might take some time,
			// pretend to already be there. Should we go into
			// TRANSITION mode ?
			// (gstreamer will go into PAUSE, then PLAYING)
			replace_var(TRANSPORT_VAR_REL_TIME_POS, target);
            projection_state_dirty_ = 1; /* explicit seek, even at same position */
		}
		service_unlock();
	}

	return 0;
}

static struct action transport_actions[] = {
	[TRANSPORT_CMD_GETCURRENTTRANSPORTACTIONS] = {"GetCurrentTransportActions", get_current_transportactions},
	[TRANSPORT_CMD_GETDEVICECAPABILITIES] =     {"GetDeviceCapabilities", get_device_caps},
	[TRANSPORT_CMD_GETMEDIAINFO] =              {"GetMediaInfo", get_media_info},
	[TRANSPORT_CMD_GETPOSITIONINFO] =           {"GetPositionInfo", get_position_info},
	[TRANSPORT_CMD_GETTRANSPORTINFO] =          {"GetTransportInfo", get_transport_info},
	[TRANSPORT_CMD_GETTRANSPORTSETTINGS] =      {"GetTransportSettings", get_transport_settings},
	[TRANSPORT_CMD_PAUSE] =                     {"Pause", pause_stream},
	[TRANSPORT_CMD_PLAY] =                      {"Play", play},
	[TRANSPORT_CMD_SEEK] =                      {"Seek", seek},
	[TRANSPORT_CMD_SETAVTRANSPORTURI] =         {"SetAVTransportURI", set_avtransport_uri},	/* RC9800i */
	[TRANSPORT_CMD_STOP] =                      {"Stop", stop},
	[TRANSPORT_CMD_SETNEXTAVTRANSPORTURI] =     {"SetNextAVTransportURI", set_next_avtransport_uri},

	//[TRANSPORT_CMD_RECORD] =                    {"Record", NULL},	/* optional */
	[TRANSPORT_CMD_NEXT] =                      {"Next", next},
	[TRANSPORT_CMD_PREVIOUS] =                  {"Previous", previous},
	[TRANSPORT_CMD_SETPLAYMODE] = {"SetPlayMode", set_play_mode},	/* optional */
	//[TRANSPORT_CMD_SETRECORDQUALITYMODE] =      {"SetRecordQualityMode", NULL},	/* optional */

    [TRANSPORT_CMD_X_APPEND_PLAYLIST_URI] = {"X_AppendPlaylistURI", x_append_playlist_uri},
    [TRANSPORT_CMD_X_CLEAR_PLAYLIST] = {"X_ClearPlaylist", x_clear_playlist},
    [TRANSPORT_CMD_X_GET_PLAYLIST_INFO] = {"X_GetPlaylistInfo", x_get_playlist_info},
    [TRANSPORT_CMD_X_GET_PLAYLIST_POSITION] = {"X_GetPlaylistPosition", x_get_playlist_position},
    [TRANSPORT_CMD_X_GET_PLAYLIST] = {"X_GetPlaylist", x_get_playlist},
    [TRANSPORT_CMD_X_GET_PLAYLIST_ENTRY] = {"X_GetPlaylistEntry", x_get_playlist_entry},
    [TRANSPORT_CMD_X_GET_PLAYBACK_HISTORY] = {"X_GetPlaybackHistory", x_get_playback_history},
    [TRANSPORT_CMD_X_GET_CURRENT_MEDIA] = {"X_GetCurrentMedia", x_get_current_media},
	[TRANSPORT_CMD_COUNT] =                  {NULL, NULL}
};

struct service *upnp_transport_get_service(void) {
	static struct service transport_service_ = {
		.service_mutex =        &transport_mutex,
		.service_id =           TRANSPORT_SERVICE_ID,
		.service_type =         TRANSPORT_TYPE,
		.scpd_url =		TRANSPORT_SCPD_URL,
		.control_url =		TRANSPORT_CONTROL_URL,
		.event_url =		TRANSPORT_EVENT_URL,
		.event_xml_ns =         TRANSPORT_EVENT_XML_NS,
		.actions =              transport_actions,
		.action_arguments =     argument_list,
		.variable_container =   NULL, // set later.
		.last_change =          NULL,
		.command_count =        TRANSPORT_CMD_COUNT,
	};

	static struct var_meta transport_var_meta[] = {
		{TRANSPORT_VAR_TRANSPORT_STATE, "TransportState", "NO_MEDIA_PRESENT",
		 EV_NO, DATATYPE_STRING, transport_states, NULL },
		{TRANSPORT_VAR_TRANSPORT_STATUS, "TransportStatus", "OK",
		 EV_NO, DATATYPE_STRING, transport_stati, NULL },
		{TRANSPORT_VAR_PLAY_MEDIUM, "PlaybackStorageMedium", "UNKNOWN",
		 EV_NO, DATATYPE_STRING, media, NULL },
		{TRANSPORT_VAR_REC_MEDIUM, "RecordStorageMedium", "NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, media, NULL },
		{TRANSPORT_VAR_PLAY_MEDIA, "PossiblePlaybackStorageMedia", "NETWORK,UNKNOWN",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_REC_MEDIA, "PossibleRecordStorageMedia","NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_CUR_PLAY_MODE, "CurrentPlayMode", "NORMAL",
		 EV_NO, DATATYPE_STRING, playmodi, NULL},
		{TRANSPORT_VAR_TRANSPORT_PLAY_SPEED, "TransportPlaySpeed", "1",
		 EV_NO, DATATYPE_STRING, playspeeds, NULL },
		{TRANSPORT_VAR_REC_MEDIUM_WR_STATUS, "RecordMediumWriteStatus", "NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, rec_write_stati, NULL },
		{TRANSPORT_VAR_CUR_REC_QUAL_MODE, "CurrentRecordQualityMode","NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, rec_quality_modi, NULL },
		{TRANSPORT_VAR_POS_REC_QUAL_MODE, "PossibleRecordQualityModes", "NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_NR_TRACKS, "NumberOfTracks", "0",
		 EV_NO, DATATYPE_UI4, NULL, &track_nr_range }, /* no step */
		{TRANSPORT_VAR_CUR_TRACK, "CurrentTrack", "0",
		 EV_NO, DATATYPE_UI4, NULL, &track_range },
		{TRANSPORT_VAR_CUR_TRACK_DUR, "CurrentTrackDuration", kZeroTime,
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_CUR_MEDIA_DUR, "CurrentMediaDuration", kZeroTime,
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_CUR_TRACK_META, "CurrentTrackMetaData", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_CUR_TRACK_URI, "CurrentTrackURI", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_AV_URI, "AVTransportURI", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_AV_URI_META, "AVTransportURIMetaData", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_NEXT_AV_URI, "NextAVTransportURI", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_NEXT_AV_URI_META, "NextAVTransportURIMetaData", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_REL_TIME_POS, "RelativeTimePosition", kZeroTime,
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_ABS_TIME_POS, "AbsoluteTimePosition", "NOT_IMPLEMENTED",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_REL_CTR_POS, "RelativeCounterPosition", "2147483647",
		 EV_NO, DATATYPE_I4, NULL, NULL },
		{TRANSPORT_VAR_ABS_CTR_POS, "AbsoluteCounterPosition", "2147483647",
		 EV_NO, DATATYPE_I4, NULL, NULL },
		{TRANSPORT_VAR_LAST_CHANGE, "LastChange", "<Event xmlns=\"urn:schemas-upnp-org:metadata-1-0/AVT/\"/>",
		 EV_YES, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_AAT_SEEK_MODE, "A_ARG_TYPE_SeekMode", "TRACK_NR",
		 EV_NO, DATATYPE_STRING, aat_seekmodi, NULL },
		{TRANSPORT_VAR_AAT_SEEK_TARGET, "A_ARG_TYPE_SeekTarget", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },
		{TRANSPORT_VAR_AAT_INSTANCE_ID, "A_ARG_TYPE_InstanceID", "0",
		 EV_NO, DATATYPE_UI4, NULL, NULL },
		{TRANSPORT_VAR_CUR_TRANSPORT_ACTIONS, "CurrentTransportActions", "",
		 EV_NO, DATATYPE_STRING, NULL, NULL },

        {TRANSPORT_VAR_X_PENDING_COUNT, "X_PendingCount", "0",
         EV_NO, DATATYPE_UI4, NULL, NULL},
        {TRANSPORT_VAR_X_PLAYLIST_POSITION, "X_PlaylistPosition", "0",
         EV_NO, DATATYPE_UI4, NULL, NULL},
        {TRANSPORT_VAR_X_PLAYLIST_LENGTH, "X_PlaylistLength", "0",
         EV_NO, DATATYPE_UI4, NULL, NULL},
        {TRANSPORT_VAR_X_PLAYLIST_REVISION, "X_PlaylistRevision", "0",
         EV_NO, DATATYPE_STRING, NULL, NULL},
        {TRANSPORT_VAR_AAT_X_PLAYLIST_DOCUMENT, "A_ARG_TYPE_X_PlaylistDocument", "",
         EV_NO, DATATYPE_STRING, NULL, NULL},
        {TRANSPORT_VAR_AAT_X_PLAYLIST_INDEX, "A_ARG_TYPE_X_PlaylistIndex", "0",
         EV_NO, DATATYPE_UI4, NULL, NULL},
        {TRANSPORT_VAR_X_STATE_REVISION, "X_StateRevision", "0",
         EV_NO, DATATYPE_STRING, NULL, NULL},
		{TRANSPORT_VAR_COUNT, NULL, NULL, EV_NO, DATATYPE_UNKNOWN, NULL, NULL }
	};

	if (transport_service_.variable_container == NULL) {
		state_variables_ = VariableContainer_new(TRANSPORT_VAR_COUNT,
							 transport_var_meta);
		transport_service_.variable_container = state_variables_;
	}
	return &transport_service_;
}

void upnp_transport_init(struct upnp_device *device) {
	struct service *service = upnp_transport_get_service();
	assert(service->last_change == NULL);
	service->last_change =
		UPnPLastChangeCollector_new(service->variable_container,
					    TRANSPORT_EVENT_XML_NS,
					    device, TRANSPORT_SERVICE_ID);
    /* Avoid sending vendor queue count in standard LastChange events. */
    UPnPLastChangeCollector_add_ignore(service->last_change,
                                      TRANSPORT_VAR_X_PENDING_COUNT);
    UPnPLastChangeCollector_add_ignore(service->last_change, TRANSPORT_VAR_X_PLAYLIST_POSITION);
    UPnPLastChangeCollector_add_ignore(service->last_change, TRANSPORT_VAR_X_PLAYLIST_LENGTH);
    /* Revision alone is the vendor change signal inside LastChange. */
    UPnPLastChangeCollector_add_ignore(service->last_change, TRANSPORT_VAR_AAT_X_PLAYLIST_DOCUMENT);
    UPnPLastChangeCollector_add_ignore(service->last_change, TRANSPORT_VAR_AAT_X_PLAYLIST_INDEX);
	// Times and counters should not be evented. We only change REL_TIME
	// right now anyway (AVTransport-v1 document, 2.3.1 Event Model)
	UPnPLastChangeCollector_add_ignore(service->last_change,
					   TRANSPORT_VAR_REL_TIME_POS);
	UPnPLastChangeCollector_add_ignore(service->last_change,
					   TRANSPORT_VAR_ABS_TIME_POS);
	UPnPLastChangeCollector_add_ignore(service->last_change,
					   TRANSPORT_VAR_REL_CTR_POS);
	UPnPLastChangeCollector_add_ignore(service->last_change,
					   TRANSPORT_VAR_ABS_CTR_POS);

	pthread_t thread;
	pthread_create(&thread, NULL, thread_update_track_time, NULL);
}

void upnp_transport_register_variable_listener(variable_change_listener_t cb,
					       void *userdata) {
	VariableContainer_register_callback(state_variables_, cb, userdata);
}
