# Projection renderer changes

## v0.4.2s — SOAP fault recovery candidate (not released)

- Preserve action-specific error codes in upnp_set_error instead of replacing them with 501.
- Validate the actual SOAP errorCode element in the navigation regression.
- v0.4.2r native collector regression and startup readiness passed; navigation boundary fault blocked further acceptance.

## v0.4.2r — recovery candidate (not released)

- Remove inherited 32-variable LastChange collector limit; preserve existing event exclusions and transaction behavior.
- Add offline regression for 70 state variables, high-index ignores and batched notifications.
- Require stable service identity and consecutive SOAP responses after deployment or rollback.
- Native build and hardware acceptance pending. The unrelated intermittent SIGSEGV remains open.

## v0.4.2 — compiled on ARM64, pending acceptance

- DEV-04b adapts Debian 0.3-1 packaging for a private engine-only package without service integration.
- Patch 0006 adds indexed Next and Previous navigation, playlist position reporting and retained history. Stop preserves the collection. Unloading clears it.
- DEV-02c imports the patched source, build inputs and history, restores upstream licensing and makes SOAP test settings configurable.

## v0.4.1a — accepted and deployed

- Patch 0005 distinguishes idle from stopped media and resets cached playback timing.

## v0.4.1

- Patch 0004 adds a native pending playlist alongside the standard next URI.

## Earlier changes

- 0003 serializes end-of-stream transitions.
- 0002 adds native repeat playback.
- 0001 releases video output at end of stream.

See NEWS for upstream history.
