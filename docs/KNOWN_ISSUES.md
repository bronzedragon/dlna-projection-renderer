# Known issues and acceptance gaps

## Intermittent segmentation fault

Open. The trigger and root cause are unconfirmed. No fix is claimed for v0.4.2. For a recurrence, record the build hash, transport state, recent actions, timing relative to end of stream and whether the process identity changed. Retain core dumps and raw logs privately. Share only redacted findings.

## v0.4.2 hardware acceptance

v0.4.1a remains deployed. The manual test covers idle, stopped, playing and paused navigation, metadata, queue counts, action availability, boundary errors and process continuity. It has not been run as part of migration.

Separately verify natural end of stream, repeated repeat-one cycles, navigation near end of stream, physical display quality and video output release. Monitor for crashes and unexpected restarts throughout. A successful build or manual navigation run alone cannot establish stability.
