# Development roadmap

Status as of 2026-12-16. This is a development plan, not a release announcement.

## Renderer engine

| Milestone | Scope | Status |
| --- | --- | --- |
| v0.1–v0.1.1 | Native renderer, HTTP DLNA media, MP4 advertisement, hardware output | Bench validated |
| v0.2.0 | Release video output at natural EOS, black idle | Bench accepted |
| v0.3.0 | Native NORMAL and REPEAT_ONE | Bench accepted |
| v0.4.0 / v0.4.0a | Standard next-media slot; serialize EOS transitions | Bench validated |
| v0.4.1 | Internal playlist queue | Bench validated |
| v0.4.1a | NO_MEDIA_PRESENT vs STOPPED lifecycle | Accepted rollback baseline |
| v0.4.1b | Initial reliability investigation | Earlier SIGSEGV not reproduced; reopened for comparison with v0.4.4c heap-corruption crash; relationship unconfirmed |
| v0.4.2 | Indexed navigation, retained history, non-destructive lookup | ARM64 compiled; first deployment blocked by LastChange assertion |
| v0.4.2r | Recovery candidate: LastChange capacity and readiness regression | Native collector test and startup passed; navigation fault found |
| v0.4.2s | Preserve action-specific SOAP error codes | Prior bench candidate; native build, live navigation and autonomous EOS/repeat protocol tests passed; retained for rollback |
| v0.4.2a | Full ordered playlist snapshot, entry/history reporting and revision notifications | Prior protocol-accepted candidate; retained for rollback |
| v0.4.2b | Current media reporting and state synchronization | Prior protocol-accepted candidate; retained for rollback |
| v0.4.3 | Repeat all | Deployed; native repeat-all, protocol regressions and HA mode selection/restoration passed; protocol-accepted rollback candidate |
| v0.4.4a | Playlist identity and permutation model | Offline model test passed (operator reported) |
| v0.4.4b | Finite shuffle and transport identity integration | Deployed; dedicated and all six regression suites passed; latest native protocol-accepted rollback candidate |
| v0.4.4c | Continuous RANDOM playback | Dedicated RANDOM acceptance passed; FI regression blocked by SIGABRT heap corruption |
| v0.4.4r | Memory integrity and navigation reliability | Investigation active; core captured; GCC ASan blocked on 39-bit VA; UBSan passed; Valgrind probe passed; symbolized core available; offline component and CLI cleanup checks passed |
| v0.4.4s | Reliability candidate and CLI cleanup | Deployed; current-media, playlist/GENA, navigation, natural EOS and repeat-one passed; repeat-all interrupted by confirmed recurring allocator abort; second core captured; root cause open |
| v0.4.4d–e | Navigation, reporting synchronization and acceptance refinements | Deferred pending reliability investigation |
| v0.4.4 | Shuffle | HA mode mapping verified; final acceptance pending |
| v0.4.5 | Controller playlist transfer | Planned |
| v0.4.6 | Enhanced metadata | Planned |
| v0.5.0 | Persistent GPU compositor | Planned |
| v0.5.1 | Alternating A/B playback channels | Planned |
| v0.5.2 | Preload and preroll | Planned |
| v0.5.3 | Moving crossfade | Planned |
| v0.5.4 | Freeze and dissolve | Planned |
| v0.5.4a | Double Freeze and Dissolve | Planned |
| v0.5.5 | Seamless repeat-one | Planned |
| v0.5.6 | Transition configuration and status | Planned |
| v0.5.7 | Adaptive hardware fallback | Planned |
| v0.5.8 | Transition performance and hardware acceptance | Planned |
| v0.6 | Fatal-error propagation, startup timeout, cold-storage tolerance, bounded retry, interruption recovery and failure policy | Planned |
| v0.7 | Enhanced Home Assistant interoperability | Planned |
| v0.8 | Hardware and output profiles | Planned |
| v0.9 | Multiple independent renderers | Planned |
| v1.0-rc1 | Pi Zero 2 W and projector acceptance | Planned |
| v1.0 | Production renderer | Planned |

## Development infrastructure

| Milestone | Scope | Status |
| --- | --- | --- |
| DEV-01 | Local Codex installation and inspection | Operational; sandbox limitations remain |
| DEV-02 | GitHub access, licensing, source migration and push | Complete (4100bc2) |
| DEV-03 | Persistent architecture and agent instructions | Documentation established |
| DEV-04a | Reproducible build, guarded deployment/rollback, status and navigation wrappers | Native build and live deployment/rollback passed |
| DEV-04b | Restore and adapt Debian packaging | Restored; native ARM64 engine and debug packages passed inspection |
| DEV-04c | Live deployment, rollback and startup readiness | Passed on bench |
| DEV-05a | Full-length autonomous EOS and repeat-one regression | Natural and repeat suites passed on Pi 3 B+ |
| DEV-05b | Further regression automation and CI | Planned |
| DEV-06 | Isolated Debian ARM64 build environment on faster hardware | Planned |
| DEV-07/08 | Optional restricted private development service and ChatGPT connectivity | Exploratory; availability and security review required |

## Appliance and controller projects

Keep OS image lifecycle separate from engine development. The intended appliance foundation is Raspberry Pi OS Lite ARM64; investigate rpi-image-gen and a custom Raspberry Pi Imager catalog before any official catalog submission. The renderer must operate without Home Assistant. An optional separate Home Assistant integration can expose richer transport and playlist information. Neither additional repository is assumed to exist.

## Immediate priority

Investigate the heap-corruption crash in [docs/RELIABILITY.md](docs/RELIABILITY.md) before shuffle-specific acceptance. Preserve v0.4.4b and earlier accepted binaries for rollback. Do not assume the earlier SIGSEGV and this SIGABRT have the same cause.
