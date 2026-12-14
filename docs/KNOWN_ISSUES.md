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

## v0.4.2b media startup error and stale PLAYING state

On 2026-12-14 engine commit 291817b passed native build, deployment readiness and initial current-media/GENA checks. The first Play request was accepted, but approximately 15 seconds later GStreamer reported an HTTP source internal data stream error (-5) and insufficient data for typefinding. Both new and legacy getters remained responsive and consistently reported zero duration and position, PLAYING/OK, with selection and queue intact. No process restart occurred. The underlying media delivery cause is unconfirmed. Source inspection confirms the GST_MESSAGE_ERROR branch in output_gstreamer.c only logs the error; it does not notify the transport or release the failed pipeline. This is a distinct error-state handling gap, not proof of an atomic getter regression or of the prior SIGSEGV's cause. Preserve diagnostic evidence, test explicit Stop/unload and media source availability, then retry current-media acceptance on the unchanged binary. Fatal-error propagation and recovery need separate acceptance; revisit in v0.6 or earlier if blocking. Do not consume a pending entry as if a failed stream reached normal EOS.

Follow-up 2026-12-14: one independent HTTP range request previously returned headers but no payload before timeout. Subsequent 15 small and three larger range transfers succeeded; ICMP was loss-free during sampling. Operator suspects disk-array spin-up, consistent with the improved warm response but unconfirmed. Stop and unload recovered the renderer without restarting; the unchanged engine then passed current-media, playlist, navigation and autonomous playback protocol acceptance. Cold-storage startup tolerance, bounded retries and fatal-error state propagation remain v0.6 requirements.

Repeat-all candidate follow-up, 2026-12-14: v0.4.3 built, deployed and passed stopped circular navigation including slot insertion and boundary faults. First autonomous Play was accepted, but about 15.14 seconds later the HTTP source reported internal data stream error (-5) and typefinding failed. No EOS occurred, and the renderer retained stale PLAYING/OK with zero timing. Subsequent 64 KiB range requests all succeeded with elapsed times approximately 0.019, 18.933 and 0.072 seconds. Disk spin-up remains a plausible but unconfirmed cause. Added bench-only bounded media readiness preflight to live playback wrappers; native error propagation and cold-storage resilience remain planned for v0.6. No engine change or claim of a repeat-all failure after actual EOS.
