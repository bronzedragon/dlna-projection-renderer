# Native repeat-all (v0.4.3 candidate)

SetPlayMode NewPlayMode=REPEAT_ALL (InstanceID=0) loops the indexed playlist in the renderer, without controller intervention. The value is advertised in AVTransport SCPD and returned by GetTransportSettings and X_GetCurrentMedia.

- Standard NextURI remains the highest-priority next selection, inserted immediately after current when consumed. It is not duplicated on subsequent loops.
- Otherwise EOS advances to the following indexed entry, wrapping last to first. Manual Next and Previous wrap in both directions for collections of two or more entries. NORMAL and REPEAT_ONE retain their existing boundary rules and standard-next arbitration.
- Single-entry repeat-all restarts using the existing repeat-one path, preserving playlist revision and advancing state revision for the timeline discontinuity. With no standard slot, manual Next and Previous still return 701.
- Wrap changes indexed position and increments playlist revision; the history prefix becomes empty at position 1. Entries and metadata are not deleted or copied on wrap. The pending count remains the number of entries after the selection, not the number of future plays.
- Switching to NORMAL immediately restores finite forward navigation, without stopping the current video. It unloads at the final natural EOS. Stop retains the collection and mode; explicit empty URI unloads it. Idle has no navigation actions even in repeat-all. Mode changes update advertised actions and state revision, not playlist revision.
- Existing error recovery behavior is unchanged; this is not a fix for fatal media source errors. Cold storage and retry tolerance remain v0.6 scope.

No special Home Assistant component is required for native looping. Actual native Home Assistant repeat-all action interoperability is a separate test. Use the guarded acceptance script with the usual fixture environment, unloaded renderer and competing automations disabled. Native compilation and deployment passed; operator reported recovery and the repeat-all acceptance retry passed on 2026-12-15. Existing-functionality regressions and native Home Assistant repeat-all selection/reporting passed on 2026-12-15; controller-driven NORMAL reset passed on 2026-12-15. Native protocol and controller mode acceptance complete.

## Acceptance command

    scripts/acceptance-eos.sh repeat-all --execute

Tests single-item boundaries, circular stopped navigation, standard-slot priority at the last item, three full autonomous transitions including wrap, unchanged collection and metadata, revision semantics, return to NORMAL and terminal unload, and single-entry autonomous restart followed by finite playback. Six full media completions are expected. Process identity must remain unchanged. Review the journal for actual EOS and physical observation separately. Run existing current-media, playlist, navigation and natural/repeat-one regressions afterwards. No forced EOS or seeks are used by the test utility.

On 2026-12-15 the full repeat-all protocol suite also passed with MEDIA_PREFLIGHT_ENABLED=false, unchanged process/invocation and zero restarts. Storage standby was not established; deliberate cold-storage resilience testing remains v0.6 scope.

Test EV also passed all five existing playback/reporting regression suites, with unchanged service identity and zero restarts. All 12 readiness probes succeeded on their first attempt.
