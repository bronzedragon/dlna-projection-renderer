# Development operations

These scripts target the existing versioned Raspberry Pi bench service. They are not a general installer or OS-image builder. Run from a normal operator shell, not as root. Review the scripts before authorizing privileged commands. No change to the rendering engine or historical patches.

## Build

From a clean, committed develop checkout:

    BUILD_JOBS=2 scripts/build.sh v0.4.2

Builds an isolated git archive in ignored build/v0.4.2/, checks GLib/GStreamer/libupnp dependencies, compiles, runs make check and Python syntax checks, verifies navigation SCPD, and writes a binary, checksum and commit manifest. No sudo, service control or installation. The version directory must not already exist; retain or move it to rebuild. The version label is supplied by the operator, not inferred from upstream's 0.3 executable version. A manifest ties it to the source commit; toolchain/path differences can change the binary hash. Dependencies are listed in README.md plus dpkg-dev and Python 3. Build log remains local.

## Status and diagnostics

    scripts/status.sh
    scripts/diagnostics.sh

These read systemd status and resource information. No raw journal, media URL, credentials or core data are emitted intentionally. Review even summarized output before publication.

## Authorized deployment

Use a locally configured RENDERER_URL (see README.md). It must resolve to this host; confirm the port identifies the intended renderer. Disable competing automations and unload the renderer before running. Do not use these scripts on production without operator approval. The scripts require the existing bench 99-mime.conf with one versioned ExecStart, and verify running/configured binary agreement before deployment.

    scripts/deploy.sh v0.4.2 --execute

This installs only the checked versioned executable, backs up 99-mime.conf, substitutes only the executable path, verifies systemd and restarts the service. No system package replacement. Retains prior binaries and the temporary crash override. A service failure requires diagnostics before rollback; no automatic restart loop or automatic rollback. If a deployment partially completes, inspect config and backups rather than rerunning blindly. The operator must keep automations disabled throughout; the local lock only serializes these scripts in the same checkout.

## Rollback

    scripts/rollback.sh v0.4.2 --execute

The argument is the version being rolled back, not the target version. For an inactive failed service only, after capturing diagnostics, append --failed-service. Active rollback requires idle state. Backup and installed binaries are retained; a subsequent attempt at the same version requires deliberate archival of prior artifacts or a new candidate version.

## Hardware test

Set RENDERER_URL and three distinct MEDIA_URL_A/B/C values in a local shell or an untracked local file. Do not publish them.

    scripts/acceptance.sh --execute

This is the existing state-changing navigation suite, gated on local idle status. It is not a full EOS or visual acceptance test. Record remaining checks in ACCEPTANCE.md and keep raw failures local. Restore normal automatic restart policy only after crash-diagnostic testing is complete.

## Engine-only Debian package (DEV-04b)

    BUILD_JOBS=2 scripts/package.sh v0.4.2

Use a clean commit with the build dependencies in `debian/control`, dpkg-dev and Python 3. See [packaging](PACKAGING.md) for provenance, paths and validation. The package builds under `build/packages/` and leaves the versioned bench executable under `/opt` and its service configuration untouched. The bench deploy and rollback scripts apply only to versioned builds.

All eight shell scripts passed individual `bash -n` checks on ARM64. The isolated bench build passed at `a84cf73`, including Python compilation and navigation SCPD checks. Live service operations and playback remain unverified.
