# Known issues and acceptance gaps

## Intermittent segmentation fault

Deferred, non-blocking by operator decision on 2026-12-14. A transient network problem, reported resolved by the operator, is suspected but not established as the cause. Subsequent navigation and autonomous playback tests did not reproduce the SIGSEGV. No corrective patch or confirmed root cause. Revisit under v0.6 network resilience or upon recurrence. For a recurrence, record the build hash, transport state, recent actions, timing relative to end of stream and whether the process identity changed. Retain core dumps and raw logs privately. Share only redacted findings.

## v0.4.2 hardware acceptance

v0.4.2s is deployed and passed the complete navigation suite on 2026-12-14. v0.4.1a remains the fully accepted rollback baseline.

Natural EOS and two repeat-one cycles passed protocol regression on 2026-12-14. Seven GStreamer EOS events subsequently corroborated the protocol results. Remaining checks: navigation near EOS, physical display quality, video output release and reboot persistence. Monitor for crashes and unexpected restarts throughout. A successful build or manual navigation run alone cannot establish stability.

## v0.4.2 AVTransport subscription abort

On 2026-12-13 the first v0.4.2 bench deployment (source 9fac29b) terminated after 1.106 seconds with SIGABRT. Journal shows AVTransport subscription followed by variable-container.c:270 assertion var_count < 32. The deployed executable matched the build hash. Core capture succeeded. The expanded AVTransport variable set has 33 entries; the inherited 32-bit ignore mask cannot represent it. This is distinct from the earlier unexplained SIGSEGV.

Recovery candidate v0.4.2r replaces the mask with dynamically sized per-variable flags, preserving initial snapshot and existing ignore semantics. An offline 70-variable regression exercises high indexes and batching. Deployment readiness now requires consecutive successful idle SOAP probes with unchanged service identity. Native collector regression and sustained startup passed; v0.4.2s subsequently passed navigation and autonomous playback protocol tests. The backtrace placed the abort in main-thread transport initialization; a concurrent subscription was observed, not established as the trigger.

## v0.4.2r navigation boundary fault

Bench build of 3604e2f passed the 70-variable regression, rollback to v0.4.1a, startup readiness and deployment. Initial idle and independent standard next slot / pending collection checks passed. Previous at the first item returned SOAP 501 with the correct boundary description instead of 701. Source inspection confirms upnp_set_error discarded its error_code argument and hardcoded 501. The v0.4.2s candidate preserves the supplied SOAP code. The navigation test now parses the actual errorCode element. Full navigation and autonomous EOS protocol checks passed on 2026-12-14; journal corroboration passed; visual acceptance remains pending. The unrelated SIGSEGV is deferred, not fixed.

## Network I/O timeout

A libsoup socket I/O timeout was logged during the first natural playback in the v0.4.2s autonomous suite on 2026-12-14. The process remained operational, reached EOS and selected the next entry. No claim of uninterrupted frames or verified automatic retry is made. Non-blocking for this protocol test; investigate network behavior in v0.6 or sooner if the fault recurs or affects playback.
