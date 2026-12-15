# v0.4.4 native shuffle design (implementation pending)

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

Design decision: RANDOM is implemented as successive shuffled passes without automatic duplicate plays within a pass, rather than independent random draws with replacement. This is chosen for seasonal video playlists and HA's repeat-all mapping. Implementation is not yet committed. v0.4.3 remains the accepted rollback engine. Production cold-storage and display-transition work remain separate.
