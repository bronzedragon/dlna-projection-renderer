# Projection renderer changes

## v0.4.4s — offline CLI cleanup (development candidate)

- Release returned SCPD XML buffers after printing in all three CLI dump helpers.
- Native v0.4.4r build passed; full leak attribution complete; v0.4.4s candidate comparison passed, with unchanged XML and renderer-owned SCPD leaks eliminated. Residual 16 KiB GLib initialization allocation tracked separately. Deployed after successful rollback recovery; current-media and playlist reporting/GENA suites passed. Navigation, natural EOS and repeat-one passed; repeat-all interrupted by a confirmed allocator abort during subsequent singleton playback. Second core captured; remaining suites and fault diagnosis pending. No claimed live crash fix.

## v0.4.4r — reliability investigation (development candidate)

- FI regression stopped during active Next; glibc reported heap corruption and the process aborted. Core and matching executable preserved locally.
- FK inventory complete; GCC ASan blocked at initialization on this environment. UBSan and Memcheck operational.
- Offline playlist, collector and metadata memory checks passed following cleanup corrections. Guard empty state values in logging. No confirmed live crash fix; native candidate build and offline CLI validation pending.

## v0.4.4c — continuous RANDOM candidate (not released)

- Advertise RANDOM; preserve current permutation when toggling between SHUFFLE and RANDOM.
- At final forward selection generate a new shuffled pass after output release, avoiding immediate same-entry repetition. Previous does not cross cycle boundaries.
- Singleton RANDOM reuses native repeat restart. Standard NextURI retains priority.
- Dedicated live RANDOM protocol acceptance passed on 2026-12-16; full regression blocked by heap-corruption abort during active Next; Home Assistant interoperability pending.

## v0.4.4b — finite shuffle candidate (not released)

- Integrate canonical payload ownership and effective entry IDs with transport navigation and playlist XML.
- Advertise SHUFFLE with finite EOS, mode switching and original-order reporting; RANDOM remains pending.
- Deployment and dedicated finite-shuffle protocol acceptance passed on 2026-12-15; all six existing regression suites subsequently passed on 2026-12-16.

## v0.4.4a — isolated shuffle model (development only)

- Fixed-capacity stable entry identity, canonical/effective ordering, forward history, reserved-slot insertion and staged random cycles.
- Offline deterministic UBSan regression harness and build-wrapper integration.
- No renderer transport or playback changes; FA passed (operator reported).

## v0.4.3 — repeat-all candidate (not released)

- Advertise and accept REPEAT_ALL, loop indexed media and preserve standard-next precedence.
- Circular Next/Previous for multi-entry repeat-all; single entry uses repeat restart without playlist revision churn.
- Refresh transport actions on mode change.
- Native build, deployment, explicit recovery and repeat-all acceptance retry passed (operator reported 2026-12-15); all five existing-functionality regression suites subsequently passed; native Home Assistant repeat-all selection/reporting passed; controller-driven NORMAL reset passed on 2026-12-15. Native protocol and controller mode acceptance complete.

## v0.4.2b — current media synchronization candidate (not released)

- Atomic X_GetCurrentMedia and standard multi-field AVTransport getters.
- Independent evented state revision for control/metadata/timeline changes without position-tick notifications.
- Correct GetMediaInfo PlayMedium to match the advertised state variable.
- Native and live protocol acceptance passed on 2026-12-14 after explicit recovery from an intermittent media source failure. Physical acceptance remains pending.

## v0.4.2a — playlist reporting candidate (not released)

- Atomic ordered playlist and history-prefix XML snapshots; one-based entry queries.
- Independent standard NextURI slot and stored metadata reporting.
- Per-process revision token and incremental LastChange revision notification.
- Native build, startup readiness, manual navigation and both autonomous playback protocol suites passed on 2026-12-14.
- Fixed Python HTTP helper/module name collision in the dedicated reporting test; added offline module initialization smoke check to future builds. Dedicated playlist and GENA acceptance passed on 2026-12-14.

## v0.4.2s — deployed bench candidate (not released)

- Preserve action-specific error codes in upnp_set_error instead of replacing them with 501.
- Validate the actual SOAP errorCode element in the navigation regression.
- Native compilation, startup readiness, complete navigation and autonomous EOS/repeat-one protocol regression passed on 2026-12-14.
- Earlier intermittent SIGSEGV deferred as non-blocking; remaining physical acceptance checks pending.

## v0.4.2r — recovery candidate (not released)

- Remove inherited 32-variable LastChange collector limit; preserve existing event exclusions and transaction behavior.
- Add offline regression for 70 state variables, high-index ignores and batched notifications.
- Require stable service identity and consecutive SOAP responses after deployment or rollback.
- Native build, collector regression and startup passed; superseded by v0.4.2s after a SOAP boundary error was discovered.

## v0.4.2 — compiled on ARM64, pending acceptance

- DEV-04b adapts Debian 0.3-1 packaging for a private engine-only package without service integration.
- Patch 0006 adds indexed Next and Previous navigation, playlist position reporting and retained history. Stop preserves the collection. Unloading clears it.
- DEV-02c imports the patched source, build inputs and history, restores upstream licensing and makes SOAP test settings configurable.

## v0.4.1a — accepted rollback baseline

- Patch 0005 distinguishes idle from stopped media and resets cached playback timing.

## v0.4.1

- Patch 0004 adds a native pending playlist alongside the standard next URI.

## Earlier changes

- 0003 serializes end-of-stream transitions.
- 0002 adds native repeat playback.
- 0001 releases video output at end of stream.

See NEWS for upstream history.
