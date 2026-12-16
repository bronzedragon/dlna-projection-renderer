# v0.4.4r — Memory integrity investigation

Status: investigation, no confirmed root cause or corrective engine patch.

## Observed behavior

On 2026-12-16 dedicated continuous RANDOM acceptance passed. FI current-media and playlist reporting/GENA suites passed. During subsequent manual navigation in NORMAL mode, active Next was accepted, then the renderer aborted with glibc's heap-corruption diagnostic. The next SOAP request was refused because the service had terminated. A core was captured with the matching executable preserved. The detecting malloc call stack came from a libupnp worker; this is not proof libupnp caused the corruption. GStreamer was initializing the next decoder concurrently. Earlier v0.4.1b SIGSEGV may be related but no common cause is established. Remaining FI suites were not reached.

## Diagnostic environment

ARM64, GCC 14.2.0, glibc 2.41, GLib 2.84.4, GStreamer 1.26.2, libupnp 1.14.20, GDB 16.3. Both GCC sanitizer libraries are present. Standalone ASan/UBSan probe fails at ASan allocator initialization before main. This resembles Debian bug 1115578 and LLVM issue 65144; kernel VA width must be checked rather than assumed. UBSan alone and Valgrind Memcheck are alternative diagnostic paths, subject to local runtime verification.

References:
- https://lists.debian.org/debian-gcc/2025/09/msg00172.html
- https://github.com/llvm/llvm-project/issues/65144
- https://valgrind.org/docs/manual/mc-manual.html

## Next steps

1. Verify kernel VA width and process resource limits; resolve package ownership of the linked libraries. Preserve core, binary and library versions; no kernel updates or global memory-layout changes during investigation.
2. Verify standalone UBSan and native ARM64 Memcheck on a valid, benign allocation/free program. Inspect apt simulation before installing new diagnostic packages; do not upgrade libraries needed to interpret the existing core.
3. Review allocation ownership and thread synchronization in transport, metadata, output and event collection. Start with offline component tests. Choose a diagnostic build and local bench configuration based on verified tooling. Instrumentation affects timing; hardware playback results under Memcheck must not be treated as performance acceptance.
4. Implement a corrective patch only on supported evidence. Run offline regressions and normal bench acceptance. Preserve the v0.4.4b protocol-accepted rollback candidate. Do not claim the fault fixed from a single passing test.

Keep raw core dumps, backtraces, private media URLs and local configuration outside the public repository. Do not expose the renderer to external networks for diagnostics. No installed renderer or service changes are made by this documentation.

## FL.1–FL.3 results (2026-12-16)

The operator confirmed a 39-bit ARM64 virtual address configuration with 4 KiB pages and unlimited shell virtual memory. The standalone UBSan probe passed. APT simulation offers Valgrind 3.24.0-3 and the matching libc6-dbg 2.41-12+rpt2+deb13u6, with zero upgrades or removals. These findings support the ASan runtime compatibility diagnosis. Actual Valgrind operation has not yet been tested. Next: install only the two proposed diagnostic packages after checking the transaction, run a benign standalone Memcheck probe, and regenerate the existing core backtrace with matching libc debug symbols. Keep the renderer and existing libraries unchanged. No corrective engine patch.

## FM results (2026-12-16)

Valgrind 3.24.0 and matching libc6-dbg were installed with no upgrades or removals. The benign standalone Memcheck probe passed with zero errors, two allocations and two frees, and zero bytes in use at exit. Symbolized core confirms malloc_consolidate, malloc_printerr and abort on a libupnp worker allocation; missing libupnp internal debug symbols prevent identifying the worker function. The track-time thread was sleeping at detection. Runtime package ownership: libupnp17t64, libixml11t64 and libupnp-dev at 1:1.14.20-1+deb13u1. Root cause remains unknown. Next run existing offline component unit tests under Memcheck, with no service or hardware changes, and check availability of exact matching library debug symbols. Do not publish local diagnostic output or core data. No corrective engine patch.

## FN.1–FN.3 results (2026-12-16)

The isolated playlist-order test passed under Memcheck with zero errors and zero outstanding allocations. The LastChange test passed its assertions but reported a 4,465-byte exit leak (32 direct, 4,433 indirect), allocated at VariableContainer_new; no invalid-access report was supplied. The harness did not clean up its container and collector. Add a collector destructor that detaches its callback before releasing owned resources, and use it in the offline test before deleting the container. This changes no live transport call path; it is test/lifecycle cleanup, not a claimed fix for the active Next abort. Repeat the original Memcheck test and UBSan wrapper. Only the matching Raspberry Pi GStreamer base plugin debug package was visible in current APT indexes; other requested debug packages were not located. Do not replace runtime packages. Root cause remains open.

## FN.2a and FN.4 (2026-12-16)

FN.2a passed: collector functional and detach checks, 747 allocations/747 frees, zero bytes outstanding and zero Memcheck errors. UBSan wrapper passed. Source review found SongMetaData_clear omitted the owned composer field; add symmetric release and reset, plus a benign offline metadata ownership/valid DIDL round-trip test and UBSan build check. The parser currently reads title, artist, album and genre; composer parsing is unchanged. Run tests/test-song-metadata.sh with and without --memcheck. This is a metadata cleanup correction, not evidence of the root cause of the live abort. Existing renderer binary unchanged; no deployment.

## FN.4 acceptance and FN.5 preparation (2026-12-16)

FN.4 passed the metadata UBSan and Memcheck tests with 245 allocations and frees, zero outstanding bytes, zero Memcheck errors. Review also identified an empty-string handling defect in the variable-change logging helper; handle empty values explicitly before checking the final character. This is a defensive correctness fix, not evidence that it caused the heap-corruption abort. Prepare a normal, versioned v0.4.4r build without installing it. Verify the existing offline unit suites and use the three service-description dump options for local Memcheck smoke checks; these options exit before live device registration, output initialization and playback. Process-lifetime allocations in the complete CLI may remain and should be reported separately. The original core and installed binary stay unchanged. Live initialization and playback reliability remain unvalidated.

## FN.5a–b results (2026-12-16)

Native v0.4.4r build at 86e3e65 passed all offline tests, five-mode SCPD validation and checksum verification. Memcheck summary runs of the transport, control and connection manager SCPD dump options reported zero memory-access errors, but definitely lost 40,508, 29,708 and 21,168 bytes respectively, two blocks each. These are separate processes, not cumulative runtime leakage. Source review confirms that the three CLI dump helpers omit release of the returned XML string; add release after printing, using the existing caller-ownership convention. The second allocation's origin is not established by summary reports. Obtain full definite-leak reports for the preserved original build and compare a new v0.4.4s build, including XML validity and output equivalence. These offline checks do not initialize playback or register a renderer, and this cleanup is not a confirmed live crash fix. Keep original v0.4.4c core and all builds; no deployment yet.

## FN.5c attribution and candidate naming correction (2026-12-16)

Full reports for the preserved v0.4.4r build attribute 24,124/13,324/4,784 bytes respectively to unreleased SCPD XML buffers and a separate 16,384-byte allocation in GLib initialization before main in each process. No original live corruption source established. FN.5d rejected the proposed two-letter suffix ra before compilation; FN.5e therefore did not run and its output comparisons are invalid. Use v0.4.4s for the CLI cleanup candidate, consistent with the existing single-letter version format. Do not change build/deploy version parsing. Verify build success and executable presence before comparing XML; retain separate logs. No installed changes.

## FN.5d–e acceptance (2026-12-16)

Native v0.4.4s build from f43a2f5 passed integrated tests, five-mode SCPD validation and executable checksum verification. Full Memcheck reports show the renderer-owned XML allocations eliminated (24,124/13,324/4,784 bytes recovered in separate transport/control/connmgr processes). Each report now has one definite 16,384-byte GLib initialization allocation; no invalid-access reports or renderer-owned definite leaks in these CLI paths. All three XML byte comparisons passed. Defer further GLib initialization allocation investigation unless runtime evidence warrants it. The original active-playback heap corruption remains unresolved. Next recover the failed service using the existing explicit failed-service rollback to the v0.4.4b protocol-accepted baseline, verify idle readiness and preserve the original core/executable. Then deploy the checksum-verified v0.4.4s candidate with the normal idle-only lifecycle wrapper and perform ordinary functional acceptance on the private bench. The build wrapper requires candidate commit to match local HEAD, so keep the local checkout at f43a2f5 until deployment completes; this documentation-only commit need not be pulled first. No installed changes performed by this record.

## FN.6 initial native acceptance (2026-12-16)

Operator reported successful explicit failed-service rollback from v0.4.4c to v0.4.4b, followed by checksum-verified deployment of v0.4.4s (built from f43a2f5). Both readiness checks passed. Service running with diagnostic Restart=no retained. Current-media and playlist reporting/GENA acceptance passed, including playback, pause/resume, Stop, selection, revision semantics and process continuity. All three media preflights succeeded on their first attempts. Continue ordinary native functional acceptance on the authorized bench using existing navigation and playback-mode suites. No new fault reported; the original heap corruption has not been conclusively attributed or corrected. Keep v0.4.4b as rollback baseline and retain original diagnostic artifacts. Restore normal restart policy only after diagnostic acceptance is complete.

## FN.6b–c native regression (2026-12-16)

Operator reported manual navigation, natural EOS and repeat-one suites passed on the deployed v0.4.4s candidate with unchanged process/invocation and zero restarts. Repeat-all multi-entry checks passed through terminal unload; the subsequent GetPositionInfo request was interrupted by a connection reset. Remaining repeat-all checks and shuffle/random suites were not completed. Current process state, termination signal, and relation to the earlier heap-corruption incident are unconfirmed. Retain diagnostic restart policy; inspect service state, journal, kernel diagnostics and any new core metadata before recovery. No new source correction or live acceptance claim.

## FN.7a–b recurring runtime abort (2026-12-16)

The v0.4.4s service terminated with SIGABRT after approximately 75 minutes of uptime, with the same glibc allocator diagnostic as the earlier v0.4.4c incident. The journal shows successful terminal EOS and unload, followed by a new singleton REPEAT_ALL session. Playback advanced normally to 12 seconds before the abort. The failure did not occur at the singleton repeat boundary. A new core was captured; automatic restart remained disabled. Supplied kernel diagnostic excerpts contain no OOM or undervoltage report. The common allocator detection signature does not establish a common original cause. Next compare symbolized backtraces using each core's corresponding executable and unchanged runtime libraries; review ownership and synchronization, and prioritize ordinary isolated component diagnostics and corrective changes supported by evidence. Preserve both cores locally. Do not publish raw diagnostics or private media information. v0.4.4b remains the last full protocol-accepted rollback candidate, not a proven crash-free build. No new engine patch or deployment.

## FN.7c–d core comparison (2026-12-16)

Both preserved symbolized cores show the same allocator detection path (malloc_consolidate, _int_malloc, malloc and three unresolved libupnp worker frames); track-time update thread was sleeping at detection in each. Original invalid memory operation remains unidentified. Matching executable build identifiers and checksums verified locally; sufficient disk space remains. Preserve private raw evidence. Next obtain exact matching Debian library debug symbols where available (Debian debuginfod or matching debug packages), without replacing runtime libraries. Prioritize ordinary source ownership review and maintenance corrections rather than additional unrelated leak cleanup. No new engine patch, deployment or acceptance claim.
