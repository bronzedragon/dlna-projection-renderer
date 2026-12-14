# Renderer architecture

## Scope

Standalone, headless DLNA/UPnP digital media renderer for unattended projection. A controller selects native media resources from a DLNA media server. The renderer fetches HTTP(S) media directly, decodes locally and outputs HDMI. Home Assistant is an optional controller, not an infrastructure dependency. No transcoding or SMB translation layer.

## Current implementation (v0.4.2 candidate)

- libupnp exposes AVTransport, RenderingControl and ConnectionManager. GStreamer handles media playback.
- The bench output uses V4L2 hardware H.264 decoding, EGL/GLES2, GBM and glimagesink with aspect ratio preserved. Audio is deliberately muted on the bench using a synchronized fakesink; this is a bench profile rather than a permanent audio design.
- A dedicated black virtual terminal and display service keep HDMI active with no terminal text. On Stop and terminal EOS the current pipeline releases video output, exposing black. The persistent compositor is future work.
- A single systemd service launches a versioned executable with local environment and drop-ins. Keep local settings outside source control.
- Source modules: src/upnp_transport.c owns AVTransport and playlist state; src/output.c abstracts the backend; src/output_gstreamer.c implements the current playback pipeline; src/upnp_service.c and variable-container.c handle service descriptions and variables.

## Session and transport semantics

| State | Meaning |
| --- | --- |
| NO_MEDIA_PRESENT | No loaded media or playlist; idle; empty actions |
| STOPPED | Media selected, not playing; queue/history retained |
| PLAYING | Playback active or accepted by backend; not proof of displayed frame |
| PAUSED_PLAYBACK | Selected media paused |

SetAVTransportURI with a new nonempty URI starts a new stopped session; an empty URI unloads it. Terminal EOS unloads the session. Explicit Stop preserves it. Standard CurrentTrack and NumberOfTracks remain per-resource rather than internal playlist indexes.

The indexed collection is bounded at 256 entries, including retained history and a reservation for the independent standard NextURI slot. URI and metadata ownership is explicit. Appending internal entries requires a loaded stopped session. X_ClearPlaylist removes forward indexed entries only; current/history and the independent standard slot remain. Standard NextURI has priority over indexed next and repeat-one on EOS; when consumed, it is inserted after the selected item. Manual Next/Previous override repeat-one without changing play mode. Navigation while playing starts the chosen media from the beginning; stopped/paused navigation selects it stopped. Invalid boundaries return 701.

X_GetPlaylistInfo exposes PendingCount. X_GetPlaylistPosition exposes one-based Position and TotalCount (zero for unloaded). Pending and total exclude the unconsumed standard slot. The current API is not a complete atomic playlist snapshot. Internal peek functions return borrowed pointers valid only while protected by the transport mutex.

## Next reporting milestone (proposal)

v0.4.2a should expose an atomic bounded snapshot with ordered entries, selected position, pending count, history prefix, separate standard slot, and a revision identifier. Consider X_GetPlaylist, X_GetPlaylistEntry and X_GetPlaybackHistory as proposed vendor actions; define exact wire format and event compatibility before implementation. A revision should change on relevant mutations and allow clients to refresh without relying on periodic position events. Distinguish stored history prefix from an independent audit of actual playback. No unbounded history.

## Synchronization and future transitions

The current EOS-driven path avoids the previously problematic about-to-finish callback. The transport mutex protects state mutations. Future preloading must copy selected URI and metadata under lock, release the lock for decoder/network work, then validate the selection or generation before committing. Avoid blocking GStreamer calls while holding locks needed by callbacks. Handle stale EOS/error events, concurrent Stop/Next, metadata updates and failures explicitly. No new concurrency model is implemented by this document.

See [TRANSITIONS.md](TRANSITIONS.md) for the proposed persistent GPU output design.

## v0.4.2a reporting implementation (candidate)

See [PLAYLIST_API.md](PLAYLIST_API.md) for the implemented XML response contract, per-process revision, history prefix semantics and report size cap. The API uses the transport mutex for a coherent stored-session snapshot and does not modify playback. Native and live validation are pending.
