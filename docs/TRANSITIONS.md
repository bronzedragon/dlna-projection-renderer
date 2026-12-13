# Video transition design (planned v0.5.x)

The accepted renderer releases video output between media items, producing a visible black interval. Preserve legacy playback until a replacement is validated on hardware. The following modes are proposed, not implemented.

| Mode | Visual behavior |
| --- | --- |
| legacy | Existing EOS-driven release and restart |
| cut | Persistent output, direct switch when incoming frame is ready |
| crossfade | Blend moving outgoing and incoming channels |
| freeze_dissolve | Hold the last displayed outgoing frame and blend into moving incoming video |
| double_freeze_dissolve | Hold the outgoing final frame and incoming first frame during the dissolve; start incoming playback afterward |
| fade_through_black | Fade outgoing image to black then fade incoming image in |

## Persistent compositor

Investigate a single GPU composition/output path (GStreamer GL mixer and glimagesink with EGL/GLES2/GBM). Use alternating A/B playback channels and hardware V4L2 decode where supported. Preserve a continuous HDMI signal, aspect ratio and black on explicit Stop/unload. Validate DMA-BUF/GLMemory interoperability and independent decoder capacity on actual Pi hardware. Do not assume two concurrent hardware decoders work.

## Double Freeze and Dissolve

This is an explicitly selectable mode, not merely a fallback.

1. Play outgoing A to completion; capture its last actually displayed frame into independently owned GPU storage.
2. Keep A visible while preparing incoming B. If needed, release A's decoder only after the independent frame copy is safe.
3. Preroll B's first displayable frame and hold it stationary.
4. Blend frozen A and frozen B with configured duration/curve until B is fully visible.
5. Commit selection and start B's playback clock and audio, without intentionally consuming/skipping B content during the dissolve.
6. Release obsolete A resources; alternate channel roles.

A single active decoder may suffice. Never retain decoder-owned buffer references past teardown as a substitute for independent ownership. Account for preroll timestamps and audio synchronization so B starts at the intended beginning.

## Control and failure semantics

During automatic transitions preserve external PLAYING semantics until B commits, unless a later protocol design explicitly changes that behavior. Metadata and selection must correspond to the committed item. A non-destructive peek is not a queue mutation. Explicit Stop cancels pending transition work, produces black and retains the selected session; Unload clears it. Manual navigation and stale decoder events require generation checks. On preload failure, use a documented bounded fallback; do not silently skip content or loop forever.

Suggested configuration names (not existing settings):

    TRANSITION_MODE=legacy
    TRANSITION_DURATION_MS=1500
    TRANSITION_CURVE=smooth
    DECODER_MODE=auto
    TRANSITION_FALLBACK=double_freeze_dissolve
    PRELOAD_ENABLED=true
    PRELOAD_TIMEOUT_MS=15000

Legacy remains the initial default until hardware validation. A/B overlap, transition timing, decoder availability, frame copies and fallback policy must be measured. Proposed defaults are subject to acceptance testing.
