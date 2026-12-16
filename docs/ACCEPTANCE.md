# Acceptance and regression gates

Compilation is not hardware acceptance. Record source commit, binary checksum, target OS/board, GStreamer version, test commands, pass/fail/pending, sanitized diagnostics, and operator visual observations. Never publish private addresses, media URLs or raw dumps.

## v0.4.2 immediate gate

1. Preserve the accepted v0.4.1a executable and configuration. Verify the candidate advertises Next, Previous and X_GetPlaylistPosition in its AVTransport SCPD (inspect supported executable options first).
2. Obtain operator authorization; ensure renderer idle, competing automations disabled and rollback available. Deploy versioned v0.4.2 without replacing the system package. Verify effective executable, service health and process identity.
3. Configure the documented RENDERER_URL and MEDIA_URL_A/B/C locally. Run tests/test-v0.4.2-navigation.py on the authorized device. Record results. The test changes playback and clears the playlist.
4. Verify separate natural EOS regression over three distinct videos, repeat-one for multiple cycles followed by normal advancement, standard next-slot arbitration and navigation close to EOS. Include stop/resume and pause/resume.
5. Verify metadata and URI updates, independent standard slot, queue/history counts, boundary faults and action availability. Ensure terminal EOS/unload produces NO_MEDIA_PRESENT and empty values; Stop retains selection and queue.
6. Confirm process identity stays constant and no unexpected restarts, deadlocks or crashes occur. Capture failure diagnostics before restart.
7. Operator confirms stationary paused frame, black Stop/idle, continuous HDMI, no unacceptable video artifacts and visible transitions. A reported command acceptance latency is not visual transition duration.
8. Test reboot persistence separately after restoring the intended normal service restart policy. Recheck display, discovery and playback. Keep any temporary core-dump override documented; do not leave Restart=no as the production default.

## Baseline evidence

v0.4.1a passed bench three-item EOS, Stop/resume, native repeat-one, standard-next arbitration, metadata and pause/resume testing. A prior SIGSEGV was observed after a transition; subsequent runs did not reproduce it. No fix or backtrace established. v0.4.2 has native ARM64 build and migration equivalence evidence, but hardware acceptance remains pending.

## Future automation

Separate offline tests (no device side effects) from explicitly authorized live SOAP tests and manual physical checks. Use configurable fixtures, bounded timeouts and clear failure exits. Do not run live tests automatically on public CI or install/deploy during builds. Exercise error paths, concurrent commands, stale callbacks and memory safety with suitable harnesses. For transition milestones add frame continuity, audio/timing, decoder resource use and cancellation tests on each target.

## Release policy

A candidate may be committed to develop before hardware acceptance. Promote accepted milestones only after evidence and rollback review. Keep known failures visible in docs/KNOWN_ISSUES.md. Do not label untested hardware or unimplemented features as supported.

## v0.4.2s navigation acceptance (2026-12-14)

Build 440c8f6 passed native compilation, collector regression, SCPD, readiness and all live navigation checks, including both boundary faults 701. Process identity and invocation remained unchanged, with no automatic restarts. Terminal unload passed. This is the deployed candidate; v0.4.1a remains the fully accepted rollback baseline. No claim of complete hardware acceptance.

## Autonomous playback regression (DEV-05a)

With competing automations disabled, the same local RENDERER_URL and three distinct MEDIA_URL_A/B/C fixtures configured, and the renderer unloaded:

    scripts/acceptance-eos.sh natural --execute
    scripts/acceptance-eos.sh repeat --execute

Each command is a separate authorized live test. Use clips longer than 20 seconds. The natural case plays A, standard slot B, internal C and verifies terminal unload. The repeat case plays A through two repeat-one wraps with C pending, returns to normal mode and advances through C to idle. Neither seeks nor sends manual Next. Polling requires observed near-end position, correct transitions, queue/metadata checks and unchanged service identity. The per-end timeout defaults to 1200 seconds and can be overridden with EOS_TIMEOUT_SECONDS (30–7200). Failures preserve state. Review journal EOS/error messages independently; polling alone is not proof of displayed frames or complete uninterrupted decoding. Confirm pause, black output, HDMI retention, actual transition appearance and near-EOS manual navigation separately. Both scripts passed on the Pi 3 B+ on 2026-12-14 with v0.4.2s (engine commit 440c8f6, test commit 49f00ae). Three natural playlist playbacks plus four playbacks in the repeat suite completed the expected protocol transitions. The same service PID and invocation persisted across navigation, natural and repeat suites, with zero automatic restarts. Physical observations, near-EOS navigation and reboot persistence remain pending. The earlier intermittent SIGSEGV is deferred as non-blocking by operator decision; investigate if it recurs or during v0.6 resilience work.

## GStreamer journal corroboration (2026-12-14)

Seven actual GStreamer EOS messages corroborate both autonomous suites. All transitions and terminal unloads occurred under the same process. EOS-to-selection log intervals were 64.6, 55.6 and 67.5 ms; repeat restart acceptance intervals were 7.8 and 6.0 ms; terminal transition to NO_MEDIA_PRESENT took 46.9 and 50.0 ms. These are software state-transition measurements, not visible frame gaps. One libsoup socket I/O timeout occurred during the first natural playback, which later reached EOS and advanced normally. Whether frames were interrupted is unverified. Expected SOAP 701 boundary faults are not regressions. Retain the network warning for v0.6 resilience work; no additional crash was observed.

## v0.4.2a candidate regression (2026-12-14)

Engine commit ab1b11a passed native ARM64 compilation, collector regression, navigation SCPD, checksum verification, versioned deployment and five consecutive readiness probes. The manual navigation suite and both full-length autonomous protocol suites passed on the same process with no automatic restarts. The dedicated playlist/GENA test failed before making any SOAP requests because its helper named http shadowed Python's http module. The helper is renamed http_request and future builds execute an offline module-initialization smoke check in addition to syntax compilation. The renderer binary is unchanged by the test-only correction. Dedicated reporting, revision and GENA acceptance remain pending, along with physical checks and journal corroboration for this candidate.

## v0.4.2a playlist reporting acceptance (2026-12-14)

Dedicated live API test at test commit 78316c9 passed: initial GENA revision, stored metadata round trip and ordered snapshot/entry/history checks, independent standard slot, every expected mutation notification, invalid/no-op/read-only revision stability and final unload/process continuity. Combined with earlier native build and playback suites on engine commit ab1b11a, v0.4.2a is the protocol-accepted bench candidate. Physical checks, near-EOS navigation, and reboot persistence remain separate; earlier intermittent SIGSEGV remains deferred.

## v0.4.2b initial acceptance (2026-12-14)

Native ARM64 build 291817b, collector regression, Python initialization, reporting SCPD and deployment readiness passed. Initial idle snapshot, legacy consistency, GENA, loaded media and independent slot checks passed. The timing test failed after a GStreamer HTTP source/typefinding error; diagnostics confirmed both legacy and vendor timing fields remained at zero with stale PLAYING/OK and a responsive process. Remaining current-media checks and playback regressions are pending. See KNOWN_ISSUES.md for the error handling gap. No renderer code change or timeout relaxation was made on this evidence.

## v0.4.2b protocol acceptance (2026-12-14)

On unchanged engine 291817b, explicit Stop after the failed HTTP stream retained selection, pending collection and standard slot, advanced state revision only, and returned STOPPED. Empty URI unloaded and advanced both revisions. No restart occurred. Follow-up HTTP benchmark: 15/15 complete 64 KiB range transfers, three complete 10 MiB transfers, 30/30 ICMP replies. Operator suspects disk array spin-up; cause not proven. Current-media acceptance retry passed every check, and subsequent playlist/GENA, manual navigation and both full-length autonomous suites passed under the same process and invocation with zero automatic restarts. v0.4.2b is the protocol-accepted candidate; journal corroboration for this candidate, visual and reboot checks remain pending. Fatal-error state propagation is still unimplemented and deferred; no claim of a network fix.

## v0.4.3 initial acceptance (2026-12-14)

Engine 109d24f passed ARM64 compilation, expanded SCPD verification, readiness and all stopped repeat-all navigation checks (single-entry boundary faults, Previous wrap, standard slot insertion after last, Next wrap). First autonomous transition timed out; journal confirms the source failed before playback initialized, with no EOS. The unchanged candidate is pending recovery and retry. A bench-only media readiness preflight now checks the three HTTP fixture ranges before live playback tests. Keep production cold-storage tests separate and preserve the prior protocol-accepted rollback candidate.

## v0.4.3 recovery and repeat-all acceptance retry (2026-12-15)

Operator reported both Test EZ (explicit Stop/unload recovery, checkout synchronization and shell syntax checks) and Test EU.1 (repeat-all acceptance with media readiness preflight) passed on the unchanged v0.4.3 candidate, engine 109d24f and preflight commit a94e48c. These are operator-reported passes. Raw retry output and journal evidence were not supplied; exact timings, PID and individual EOS messages are not independently verified. Existing-functionality regression (EV), Home Assistant repeat-all interoperability (EW), visual checks, near-EOS race checks and reboot persistence remain pending. Earlier media startup failure and suspected cold-storage wake-up latency remain documented for v0.6.

## v0.4.3 repeat-all without preflight (2026-12-15)

Test EU.2: MEDIA_PREFLIGHT_ENABLED=false scripts/acceptance-eos.sh repeat-all --execute passed all stopped navigation, standard slot priority, natural A/B/C wrap, Stop retention, NORMAL terminal unload and single-entry repeat-all assertions. Full supplied protocol output confirms unchanged service process/invocation and zero restarts, ending unloaded. This validates repeat-all without fixture preflight, not a controlled cold-storage startup test: disk standby at test start was not established. Journal and physical observation remain separate. EV regression and EW Home Assistant interoperability remain pending.

## v0.4.3 existing-functionality regression (2026-12-15)

Test EV passed on engine 109d24f with checkout e5b4f76: current-media synchronization, playlist reporting and GENA, manual indexed navigation, full natural EOS and repeat-one suites. All 12 media readiness range transfers succeeded on attempt one, with elapsed times from approximately 11 to 614 ms. Supplied protocol output confirms unchanged process/invocation from deployment, zero restarts and final unloaded state. Native repeat-all and existing-functionality protocol acceptance are complete; Home Assistant interoperability (EW), journal corroboration, visual and near-EOS race checks, and reboot persistence remain separate. No production cold-storage fix is claimed.

## v0.4.3 Home Assistant repeat-all interoperability (2026-12-15)

Tests EW.1–EW.3 passed: operator supplied renderer GetTransportSettings output showing REPEAT_ALL and native Home Assistant media player template output showing idle, repeat all and shuffle False. No custom integration was needed. EW.4 controller-driven reset to NORMAL remains to be confirmed. Native protocol and repeat-all regression acceptance are already complete. Journal corroboration, physical display, near-EOS race and reboot checks remain separate.

## v0.4.3 Home Assistant NORMAL reset (2026-12-15)

Test EW.4 passed: operator supplied GetTransportSettings showing NORMAL after the Home Assistant repeat-off procedure. Native repeat-all, existing protocol regressions and controller mode selection/restoration are complete. Retain v0.4.3 as the latest protocol-accepted rollback candidate. Physical output, journal corroboration, near-EOS race, reboot persistence and cold-storage resilience remain separate. No renderer code change.

## v0.4.4a isolated model (2026-12-15)

Operator reports FA passed on fec3620 (standalone strict C/UBSan playlist model test). No raw output supplied; recorded as operator-confirmed. v0.4.3 deployed engine remains unchanged. Finite shuffle integration is the next candidate.

## v0.4.4b finite shuffle deployment and acceptance (2026-12-15)

Operator supplied FC/FD logs showing successful checksum-verified deployment over v0.4.3, stable identity and five idle SOAP readiness probes. All three media readiness transfers succeeded on attempt one. Stopped shuffle identity, duplicate URI, history, slot insertion, clear and boundary assertions passed, followed by three natural shuffled media completions and one singleton completion. Both terminal unload checks passed, with unchanged process/invocation and zero restarts. The standalone FB build output was not supplied separately. Existing-functionality regression FE remains pending. Earlier Home Assistant template showed idle/repeat off/shuffle True; matching renderer-side mode confirmation is still needed. No claim of continuous RANDOM support, physical display acceptance or cold-storage resilience.

## v0.4.4b complete regression (2026-12-16)

Test FE passed all six existing suites: current media, playlist/GENA, indexed navigation, natural EOS, repeat-one and repeat-all. All 15 preflight range requests succeeded on attempt one. The supplied output confirms unchanged service process/invocation from FC/FD, zero restarts and terminal unloaded state. v0.4.4b is the latest native protocol-accepted rollback candidate. Home Assistant screenshot also shows playing state, media title, progress and available controls; it does not establish control execution or shuffle mode round-trip. Full five-mode HA verification remains pending. Separate FB build log, journal corroboration, visual, race, reboot and cold-storage acceptance remain outstanding.

## v0.4.4c continuous RANDOM dedicated acceptance (2026-12-16)

Test FH passed on the continuous RANDOM candidate. Supplied output confirms stopped navigation boundaries, no-op stability, standard slot priority, manual wrap, two complete three-entry randomized passes with natural cycle wrap, conversion to finite SHUFFLE, singleton repeat, return to NORMAL and terminal unloaded state. All eight natural media completions passed the protocol checks with unchanged process/invocation and zero restarts. The three 64 KiB preflight transfers all succeeded on their first attempt (approximately 19.051, 0.095 and 0.126 seconds). Slow first response remains consistent with suspected storage wake-up; actual standby and cause were not independently established. Preflight accommodated the delay, but this is not a production cold-storage resilience fix. Separate FF build and FG deployment outputs were not supplied with FH. FI existing-functionality regression, shuffle-specific GENA checks, full HA five-mode interoperability, journal corroboration, physical display, race and reboot acceptance remain outstanding. Retain v0.4.4b as the latest fully regression-accepted rollback candidate.

## FI/FJ/FK/FL reliability findings (2026-12-16)

FI current-media and playlist/GENA suites passed, followed by stopped navigation assertions. Active Next was accepted but the subsequent SOAP connection was refused. Remaining suites were not reached. FJ confirmed SIGABRT, glibc allocator heap-corruption detection, core captured and no automatic restart. The aborting allocation stack entered libc from libupnp; the original invalid memory operation and component responsible are not identified. FK inventory confirmed GCC 14.2.0, glibc 2.41, GLib 2.84.4, GStreamer 1.26.2, libupnp 1.14.20 and GDB 16.3. FL standalone ASan probe failed during runtime allocator initialization, before main. This separate diagnostic limitation is not a renderer test failure. See RELIABILITY.md. Preserve local evidence and installed libraries. No raw logs/core dumps or host identifiers committed.

FL.1–FL.3 passed on 2026-12-16: kernel VA width 39 bits, 4 KiB pages, UBSan probe successful, and APT simulated installation of Valgrind plus matching libc debug symbols with no upgrades or removals. Runtime Memcheck verification and symbolized core analysis remain pending.

FM.1–FM.4 passed on 2026-12-16: matching glibc symbols and Valgrind installed without upgrading existing libraries; standalone Memcheck zero errors and leaks; existing core symbolized and runtime package ownership resolved. Original corruption source remains unconfirmed. Offline component memory checks next.

FN.1 passed with zero Memcheck errors/leaks. FN.2 functional assertions passed but exit cleanup leaked 4,465 bytes; no invalid accesses reported. FN.3 found matching GStreamer base debug package only in existing indexes. Collector/test cleanup added for repeat offline checks; not a crash fix. No live deployment.

FN.2a passed on 2026-12-16: LastChange cleanup, 747 allocations and frees, zero errors/leaks, UBSan passed. FN.4 metadata composer cleanup and ordinary round-trip regression added; execution pending. Live heap-corruption cause remains unknown.

FN.4 passed on 2026-12-16: metadata UBSan and Memcheck, 245 allocations/frees, zero errors and outstanding bytes. FN.5 offline candidate build and service-description smoke checks pending. Empty-value logging guard added as a defensive correction; live crash root cause remains unresolved.

FN.5a passed on 2026-12-16 (86e3e65 native v0.4.4r). FN.5b reported zero memory access errors but definite exit leaks of 40,508/29,708/21,168 bytes for transport/control/connmgr respectively. CLI XML buffer cleanup added; full leak attribution and comparison with v0.4.4s pending. No live playback acceptance or deployment.

FN.5c passed leak attribution: per-service XML allocation plus a 16 KiB pre-main GLib allocation. FN.5d/e blocked by invalid two-letter candidate suffix; no corrected executable or valid comparison. Retry as v0.4.4s. Live crash investigation remains open.

FN.5d/e passed on 2026-12-16: v0.4.4s build at f43a2f5; all three CLI XML outputs unchanged; renderer-owned SCPD leaks eliminated, with the same 16 KiB pre-main GLib allocation remaining per separate process. Live reliability is not established. Recover the accepted baseline before normal candidate deployment and functional checks.

FN.6 initial deployment and live checks passed on 2026-12-16: explicit recovery to v0.4.4b, deploy v0.4.4s (f43a2f5), five idle readiness probes, current-media and playlist reporting/GENA suites with process continuity. Remaining native acceptance and root cause investigation pending.

FN.6b passed native manual navigation. FN.6c natural EOS and repeat-one passed; repeat-all multi-entry loop and unload passed, then GetPositionInfo connection reset interrupted the suite. Shuffle/random not reached. Service diagnostics pending; no confirmed cause or complete native acceptance.

FN.7a–b confirmed v0.4.4s SIGABRT with the same glibc heap-corruption detection signature as v0.4.4c. A second core was captured during active singleton REPEAT_ALL playback, before its first repeat boundary. Root cause remains unknown; matching-core backtrace comparison pending. No new acceptance or release claim.

FN.7c–d completed: both symbolized core reports show matching allocator detection stacks in libupnp worker context. Matching executable identities preserved locally. Original cause remains unconfirmed; library symbol availability and ownership review next.
