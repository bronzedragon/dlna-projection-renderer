# v0.4.4 native shuffle design

## Controller compatibility

Home Assistant's upstream DLNA DMR implementation was inspected on 2026-12-15:
- https://github.com/home-assistant/core/blob/dev/homeassistant/components/dlna_dmr/const.py
- https://github.com/home-assistant/core/blob/dev/homeassistant/components/dlna_dmr/media_player.py

Use the standard CurrentPlayMode values NORMAL, REPEAT_ONE, REPEAT_ALL, SHUFFLE and RANDOM. The native integration exposes SHUFFLE and RANDOM as shuffle enabled; it exposes RANDOM and REPEAT_ALL as repeat all. Thus SHUFFLE is finite shuffled playback, and RANDOM is continuous randomized playback in this renderer. The proposed vendor SHUFFLE_NOREPEAT value is unnecessary and must not be advertised. HA does not represent shuffle plus repeat-one independently; allow its documented mode fallback rather than inventing a sixth mode. Verify actual installed HA version on the bench.

## Ordering and history

Maintain a canonical collection in controller insertion order and a separate effective playback order (or equivalent stable entry identity + permutation). Identity is per entry, not URI: duplicate URIs may have different metadata. Preserve all original URI/metadata associations. Existing playlist Position, PendingCount, HistoryCount and X_GetPlaybackHistory continue to refer to the effective playback order. Expose original ordering separately with stable entry identifiers or original-order indices, without changing the meaning of the existing report fields. Specify the new report schema before coding; keep existing normal-mode responses backward compatible.

On entering a shuffle mode with media selected, keep the current item and already traversed prefix, randomize only the pending suffix. Previous traverses that cycle's actual selection order, and Next retraces forward history before unvisited items. Explicit Previous/Next may replay visited entries; automatic advancement must not repeat an entry during one forward pass. On leaving shuffle, retain current and visited prefix, restore canonical relative ordering of pending entries. Do not interrupt current playback on mode change. On a fresh RANDOM cycle, permute the entire remaining collection and avoid immediate same-entry repeats if there are multiple entries. Reset cycle-local history at wrap; do not claim an unbounded playback audit or cross-cycle Previous. A one-item RANDOM collection uses existing single-item repeat behavior. A one-item SHUFFLE collection ends naturally.

The independent standard NextURI slot always wins on forward selection/EOS, and is inserted once after current into effective order, retaining its metadata. Define canonical insertion consistently (after current canonical entry); append remains stopped-only and adds one new pending entry at a randomized position in shuffle. Clear removes the effective pending suffix, preserving current/history and the standard slot; unload resets all collection/permutation state. Respect the 256-entry capacity including reserved next slot. Duplicate URI identity and standard-slot insertion must not cause skipped or repeated entries by accident.

## Concurrency and revisions

All mutation and reporting remain under the transport lock. Non-destructive peek must not advance random state or change order; random choice for next cycle must be reserved at actual selection, or computed and stored during an earlier committed mutation. Use the existing serialized GStreamer main-context navigation path. Commit effective order, selected entry and counters atomically. A mode-only change advances state revision; if effective order changes, also advance playlist revision exactly once. No-op mode writes must not reshuffle. Automatic timing ticks must not advance revisions. Preserve standard SOAP errors and state semantics. Fatal media error behavior is still v0.6 scope.

## Implementation and test sequence

1. Introduce and unit-test the order/identity model separately from GStreamer. Verify permutations, duplicate URIs, capacity and stable selection across insertion/clear/mode changes. Use deterministic seed injection only in offline tests.
2. Integrate model with existing transport selection, snapshots, history and revision notifications. Verify no change in NORMAL/REPEAT_ONE/REPEAT_ALL paths.
3. Add stopped navigation tests and autonomous finite SHUFFLE and continuous RANDOM tests, including wrap, single-entry cases, standard slot priority and return to NORMAL. Assert sets and identities rather than an exact random sequence. Assert original ordering/metadata round trip. Include read-only/no-op stability and no per-tick event churn.
4. Native ARM64 compile, SCPD five-mode check, deploy v0.4.4, run live acceptance and previous regression suites.
5. Reload native Home Assistant DLNA DMR integration if necessary to refresh advertised supported modes; verify shuffle on/off and repeat off/all mapping in both directions. Verify REPEAT_ONE fallback behavior separately.

Design decision: RANDOM is implemented as successive shuffled passes without automatic duplicate plays within a pass, rather than independent random draws with replacement. This is chosen for seasonal video playlists and HA's repeat-all mapping. The isolated identity/order model is implemented in v0.4.4a; live integration is pending. v0.4.3 remains the accepted rollback engine. Production cold-storage and display-transition work remain separate.

## v0.4.4a isolated order model

src/playlist-order.[ch] uses fixed-capacity canonical and effective arrays of nonzero 64-bit session-local entry IDs, and current position plus high-water frontier. Payload ownership is external: the integrated transport must map each ID to its own URI and metadata even for duplicate URIs. The model has no GStreamer/UPnP dependencies and never accesses media. It preserves forward history after Previous when toggling shuffle: only the unvisited suffix beyond the frontier is shuffled or restored to canonical relative order. Clear truncates at current, including forward history, matching the existing clear contract. New standard-slot insertion selects the inserted ID and adjusts frontier while preserving forward history. Ordinary append reserves space for a nonempty independent slot. Reset invalidates session-local IDs. The caller supplies bounded random draws, and production will use GLib randomness; test draws are deterministic. RANDOM cycle can be staged on a value copy and committed after output release. This model deliberately does not implement transport mode advertising, autonomous playback, URI ownership or revision logic yet.

### Reporting contract for integration

Keep existing Playlist version=1 attributes, index and role semantics in effective order. Add optional per-entry id (decimal session-local identifier) and originalIndex (one-based canonical position), retaining URI and URIMetaData unchanged. X_GetPlaylistEntry stays indexed by effective position and existing output shape; original ordering can be reconstructed by sorting snapshot entries on originalIndex. History remains a prefix of the effective order, not a chronological audit. Clients must discard IDs on session replacement or renderer restart. Revision changes when effective order or collection changes; no-op mode writes and reads do not alter it. Existing consumers can ignore optional XML attributes. Canonical ordering is controller insertion order with standard slot inserted after current canonical entry. No new SOAP output fields in this sub-milestone.

Run bash tests/test-playlist-order.sh on the Pi before integrating. The build wrapper now runs the same offline UBSan test. No installed renderer update is required. Native and local execution results remain to be recorded.

## v0.4.4b finite transport integration

The transport now owns URI/metadata in canonical order and selects through the tested effective ID permutation. SHUFFLE is advertised and accepted; RANDOM remains unsupported until v0.4.4c. EOS follows the effective order and unloads at its end. Normal, repeat-one and repeat-all retain their existing selection rules. Mode changes preserve the selected item and high-water visited prefix. OriginalIndex and id are emitted on all playlist/history entries; existing SOAP shapes and XML version remain unchanged. Session replacement invalidates IDs. The standard slot inserts after current in both orders, and clear compacts payloads according to retained canonical IDs. Revision advances on effective reorder only, in addition to existing collection/selection changes. FA was operator-confirmed passed; native integration compile and live checks remain pending.

### Finite shuffle acceptance

Run `scripts/acceptance-eos.sh shuffle --execute` on the idle deployed v0.4.4b bench. Stopped tests validate duplicate URI identities, canonical ordering, history frontier, no-op revision stability, standard slot canonical insertion, clear/compaction and boundaries. Autonomous tests play a three-entry permutation and one singleton to natural completion without seeks. Then run existing current-media, playlist, navigation, natural, repeat-one and repeat-all regression suites. A forward wrap in non-shuffle REPEAT_ALL resets the frontier; Previous does not, even for two entries. Native compilation and live execution remain pending.

On 2026-12-15, FC/FD passed: versioned deployment, five idle probes, stopped shuffle assertions, three natural shuffled completions and one singleton completion, terminal unload and unchanged process/invocation with zero restarts. All three preflight probes succeeded on their first attempt. Separate FB build output and FE regression results remain outstanding; v0.4.3 is retained as the accepted rollback baseline. Continuous RANDOM is not implemented in this candidate.

## v0.4.4c continuous RANDOM integration

FE passed on 2026-12-16 (all six prior regression suites, 15/15 first-attempt preflight probes, unchanged process and invocation). RANDOM now shares the existing SHUFFLE flag and effective ordering: switching between the two changes mode/state but not playlist order or revision. At the last entry a non-destructive next peek advertises a cycle transition with no random draw and no URI selected. Only after output_stop succeeds does the transport generate and commit the next permutation, reset position/frontier and increment playlist revision once under the lock. This preserves canonical payload ownership and prevents same-entry immediate repeats (duplicate URIs remain distinct IDs). Standard NextURI still wins, including at the last entry. Previous never crosses the RANDOM cycle start; manual Next at the last entry starts a new cycle. Singleton RANDOM uses the repeat seek/restart path without changing playlist revision. Failure policy is unchanged; no cold-storage recovery fix. Compile/live validation pending.

### Continuous RANDOM acceptance

Run `scripts/acceptance-eos.sh random --execute` against the deployed idle candidate. Stopped checks cover mode-only changes, read-only boundary peeks, repeated mode write, slot priority at boundary with duplicate URI, stable canonical identities, manual wrap and no cross-cycle Previous. Full-duration checks cover two three-entry randomized passes (with natural wrap), conversion to finite SHUFFLE at last entry, singleton repeat and return to NORMAL. Eight natural completions in total. No seeks or forced EOS. Run existing suites including finite shuffle afterwards. Test code and integration remain pending native execution; HA controller mapping and GENA-specific reorder checks follow.

FH passed on 2026-12-16: all stopped RANDOM assertions and eight full-length natural completion checks, terminal unload and unchanged service identity with zero restarts. Preflight succeeded on all fixtures despite an approximately 19-second first transfer. FI regression and shuffle-specific GENA checks remain pending; full five-mode Home Assistant mapping is not yet accepted. Separate build/deployment output was not supplied with this test.
