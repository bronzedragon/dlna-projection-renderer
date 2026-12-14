# Playlist reporting v0.4.2a (candidate)

All actions are AVTransport:1 vendor extensions; InstanceID must be 0. Reports represent a coherent point-in-time copy of the stored session under the transport lock. They do not alter playback or consume a next slot. Standard GetMediaInfo/GetPositionInfo remain unchanged.

| Action | Additional input | Outputs |
| --- | --- | --- |
| X_GetPlaylist | none | Revision (decimal string), Playlist (XML string) |
| X_GetPlaylistEntry | Index (one-based ui4) | Revision, URI, URIMetaData |
| X_GetPlaybackHistory | none | Revision, History (XML string) |
| X_GetPlaylistPosition | none | Position, TotalCount (now sampled atomically) |

The Playlist document has root Playlist with attributes version="1", revision, position, totalCount, pendingCount, historyCount. Its StandardNext child contains URI and URIMetaData (both empty if absent), followed by Entry children with one-based index and role=history/current/pending and URI and URIMetaData children. Metadata is the original stored metadata, not the live stream-generated metadata. XML text is escaped; parse the SOAP output string as a second XML document. The History document uses the same attributes and only the entries before the selected index. History is a retained navigable prefix, not proof of past playback or an audit trail. A backward navigation can shrink it. Current and forward entries are excluded. No entry or slot survives terminal unload.

Example (SOAP output decoded):

    <Playlist version="1" revision="3" position="1" totalCount="2" pendingCount="1" historyCount="0"><StandardNext><URI>http://example.invalid/b.mp4</URI><URIMetaData></URIMetaData></StandardNext><Entry index="1" role="current"><URI>http://example.invalid/a.mp4</URI><URIMetaData></URIMetaData></Entry><Entry index="2" role="pending"><URI>http://example.invalid/c.mp4</URI><URIMetaData></URIMetaData></Entry></Playlist>

The slot is independent and not included in indexed counts until consumed. A large report over 4 MiB before outer SOAP serialization returns 501; fall back to X_GetPlaylistPosition and X_GetPlaylistEntry, comparing revisions and retrying on change. GetMediaInfo exposes the independent slot. Index 0, malformed or out of range yields 402. A different instance yields the existing invalid-instance fault. All getters preserve state.

## Revision

X_PlaylistRevision is a decimal unsigned 64-bit string, initialized to 0 per process lifetime. It advances on new session load, append, successful navigation selection commit (including autonomous advance and standard-slot consumption), changes to the standard slot URI or metadata, effective forward clear and nonempty unload. It does not change on getters, no-op slot writes/clears, Stop, Pause, Play, Seek, play-mode changes, repeat-one restart or live stream metadata changes. A failed playback start after a committed selection may still change the revision because the selection actually changed. Revision is a change token, not a globally persistent identity; invalidate cache on service restart, resubscription or discontinuity. Existing indexed count variables remain excluded from incremental LastChange. Revision changes appear inside LastChange as X_PlaylistRevision; clients should use the newest value as an invalidation hint, then query the authoritative snapshot. Initial LastChange includes the existing state snapshot. No separate GENA event variable is advertised for the revision.

The 4 MiB cap limits individual reports; it is not a global bound on all concurrent SOAP responses. The existing 256-entry and per-entry URI/metadata limits remain unchanged.

## Testing

Native build, live navigation and natural EOS/repeat protocol regressions passed on 2026-12-14. Dedicated read-only reporting and GENA subscription/delta acceptance remain pending after correcting a Python test initialization error. No production release or Home Assistant custom integration is claimed.

Run from the repository root with local fixture environment configured, competing controllers disabled and the v0.4.2a candidate deployed and unloaded:

    scripts/acceptance-playlist.sh --execute

This suite performs stopped-session mutations, tests metadata escaping, checks read-only/fault/no-op revision stability, and creates an actual temporary local IPv4 GENA callback server. It does not play video and leaves the renderer idle on success. On failure it preserves the session and removes the test subscription. Then run the existing navigation and natural/repeat suites on the same candidate. The tests require no extra Python dependencies.
