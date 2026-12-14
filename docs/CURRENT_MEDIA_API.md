# Current media reporting v0.4.2b (candidate)

AVTransport:1 vendor action X_GetCurrentMedia accepts InstanceID=0 and returns a flat SOAP response. Every field is sampled under one transport mutex acquisition. Timing values are the renderer's cached samples, not an instantaneous decoder query or proof of a displayed frame.

| Fields | Meaning |
| --- | --- |
| StateRevision, PlaylistRevision | Independent decimal 64-bit process-local invalidation tokens |
| CurrentTransportState, CurrentTransportStatus, CurrentSpeed, PlayMode | Authoritative transport and mode |
| CurrentURI, CurrentURIMetaData, TrackURI, TrackMetaData | Current live URI and metadata; stored original playlist metadata remains available via X_GetPlaylistEntry |
| NrTracks, Track | Per-resource standard UPnP track counts, 0 idle and 1 for a selected resource |
| MediaDuration, TrackDuration, RelTime | UPnP H:MM:SS cached timing; zero when unloaded; zero position on Stop |
| NextURI, NextURIMetaData | Independent standard slot, not the next indexed entry |
| Position, TotalCount, PendingCount | Indexed collection position and counts |
| Actions | Current comma-separated standard transport actions |

The standard GetMediaInfo, GetPositionInfo, GetTransportInfo, GetTransportSettings and GetCurrentTransportActions now sample all output fields atomically as well, preserving their advertised response shapes. GetMediaInfo PlayMedium now uses the advertised PlaybackStorageMedium variable instead of the PossibleRecordStorageMedia variable. Separate requests are not a single transaction; use X_GetCurrentMedia for a coherent combined snapshot.

## State invalidation

X_StateRevision is a decimal unsigned 64-bit string, starts at zero per renderer process, and is included in incremental LastChange when relevant state changes. Changes to transport state/status/speed, current metadata/URI, cached duration, available actions, mode or playlist revision advance the token once per locked mutation. Successful explicit seek and autonomous repeat-one restart also advance it to indicate a discontinuity. Regular relative-position polling does not advance the token or generate per-second notifications. Cached duration discovery may create an additional revision independently of Play. Coalesced notification delivery and separate SOAP calls mean revisions need not be observed consecutively. Do not treat the token as a timestamp or persistent session identifier.

A controller should refresh X_GetCurrentMedia on invalidation or resubscription, periodically poll timing during playback, stop extrapolating on pause/stop/unload, and clear stale media fields when NO_MEDIA_PRESENT. Restart/reconnect invalidates its cache. X_PlaylistRevision still changes only on playlist mutations. This engine change does not modify native Home Assistant caching or implement the planned custom integration.

## Acceptance

Verify idle zeros, loaded STOPPED, playing/paused timing, Stop retention, manual Next/Previous, repeat mode and unloading, unchanged playlist revision on transport-only commands, state invalidation via GENA, and consistency with legacy getters at stable states. Natural EOS and visual regressions remain separate.

Run the guarded live test after deployment with the usual local media variables, disabled competing automations and idle renderer:

    scripts/acceptance-current-media.sh --execute

The test uses a local GENA callback and checks idle and stopped legacy consistency, independent slot, state versus playlist invalidation, timing advancement, pause, resume, Stop, selection and unload. Use the established long MP4 fixtures. Then run playlist reporting and navigation regressions. Repeat-one and autonomous EOS remain covered by the existing EOS suites; physical observation and reboot checks remain separate. No actual Home Assistant client change is included.
