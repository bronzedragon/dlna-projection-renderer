# Known issues and acceptance gaps

## Intermittent segmentation fault

Open. The trigger and root cause are unconfirmed. No fix is claimed for v0.4.2. For a recurrence, record the build hash, transport state, recent actions, timing relative to end of stream and whether the process identity changed. Retain core dumps and raw logs privately. Share only redacted findings.

## v0.4.2 hardware acceptance

v0.4.1a remains deployed. The manual test covers idle, stopped, playing and paused navigation, metadata, queue counts, action availability, boundary errors and process continuity. It has not been run as part of migration.

Separately verify natural end of stream, repeated repeat-one cycles, navigation near end of stream, physical display quality and video output release. Monitor for crashes and unexpected restarts throughout. A successful build or manual navigation run alone cannot establish stability.

## v0.4.2 AVTransport subscription abort

On 2026-12-13 the first v0.4.2 bench deployment (source 9fac29b) terminated after 1.106 seconds with SIGABRT. Journal shows AVTransport subscription followed by variable-container.c:270 assertion var_count < 32. The deployed executable matched the build hash. Core capture succeeded. The expanded AVTransport variable set has 33 entries; the inherited 32-bit ignore mask cannot represent it. This is distinct from the earlier unexplained SIGSEGV.

Recovery candidate v0.4.2r replaces the mask with dynamically sized per-variable flags, preserving initial snapshot and existing ignore semantics. An offline 70-variable regression exercises high indexes and batching. Deployment readiness now requires consecutive successful idle SOAP probes with unchanged service identity. Native regression, live subscription and playback acceptance remain pending; no claim that the prior intermittent SIGSEGV is fixed.

## v0.4.2r navigation boundary fault

Bench build of 3604e2f passed the 70-variable regression, rollback to v0.4.1a, startup readiness and deployment. Initial idle and independent standard next slot / pending collection checks passed. Previous at the first item returned SOAP 501 with the correct boundary description instead of 701. Source inspection confirms upnp_set_error discarded its error_code argument and hardcoded 501. The v0.4.2s candidate preserves the supplied SOAP code. The navigation test now parses the actual errorCode element. Full navigation, EOS and visual acceptance remain pending. The earlier intermittent SIGSEGV is still unresolved.
