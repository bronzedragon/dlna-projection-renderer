# Hardware and output profiles

## Bench and target matrix

| Hardware | Role | Evidence |
| --- | --- | --- |
| Raspberry Pi 3 B+ (1 GB) | Current physical development renderer | Debian Trixie ARM64, GStreamer 1.26.2; native hardware video and v0.4.1a playback validated |
| Raspberry Pi Zero 2 W (512 MB) | Primary eventual compact target | Not yet validated; memory and decoder limits important |
| Raspberry Pi 4 / 5 | Additional target and faster development | Renderer acceptance pending |
| Bench HDMI monitor | Current display | 1920x1200 EDID; used instead of projector to conserve lamp |
| Ricoh PJLink projector | Intended deployment | Actual projector acceptance pending |

## Bench pipeline

The working profile uses the following GStreamer environment and sink options, with the DRM device selected for the host (example only):

    GST_PLUGIN_FEATURE_RANK=v4l2h264dec:512
    GST_GL_WINDOW=gbm
    GST_GL_PLATFORM=egl
    GST_GL_API=gles2
    GST_GL_GBM_DRM_DEVICE=/dev/dri/card0
    VIDEO_PIPELINE=glimagesink force-aspect-ratio=true
    AUDIO_PIPELINE=fakesink sync=true

The earlier kmssink attempts encountered display/plane allocation and performance problems on this bench. Do not regress the working GL path without comparative tests. Card numbering, supported decoders and EGL/GBM capabilities vary by board and OS. No claim of universal resolution or dual-decoder support.

Keep HDMI active on idle and stopped; the bench uses a dedicated black virtual terminal. The future compositor must supply black without visible shell output. Verify reboot behavior separately.

## Resource constraints and build separation

The Pi 3 is resource-constrained; avoid concurrent heavy builds and physical playback testing. Pi Zero 2 W requires tighter memory budgets. Prefer a matching Debian ARM64 build container on faster hardware for compilation and unit tests. GPU/DRM, display quality, thermals, decoder capacity and transition behavior still require physical target testing. Do not expose the physical runner to untrusted public pull requests.

Keep host addresses, media URLs, account names, UUIDs and runtime configuration local. Report sanitized hardware results only.
