# DEV-04b — Debian packaging restoration

Status: package builder prepared; local packaging import and native validation pending.

## Codex assignment

Work on a clean develop checkout. Read AGENTS.md and this document.

The original Debian 0.3-1 source is available in the existing local development tree, specifically the debian/ directory of the original gmrender-resurrect-0.3 source. Read that tree without modifying it. If unavailable, stop and report rather than guessing. Debian source reference: https://sources.debian.org/src/gmrender-resurrect/0.3-1/.

1. Inventory original Debian packaging source. Preserve its copyright notices, original changelog and attribution; record provenance and intentional changes. Do not copy generated debhelper files, package staging directories, logs or binary products. Compare against a fresh 0.3-1 source extraction if needed.
2. Adapt the packaging for this already-patched source. Use source and binary package name dlna-projection-renderer; use version 0.4.2-1 for this candidate. Do not reuse the Debian package name gmediarender, apply the six patches again, or carry upstream quilt patches already incorporated into the source.
3. Preserve upstream and Debian license/attribution in debian/copyright; distinguish original packaging from project changes. Retain the original Debian changelog in a clearly labeled provenance file. Use the locally configured Git author identity for new packaging changelog entries, not an invented maintainer address.
4. Use debhelper and Autotools based on the original rules. Configure with --prefix=/usr --bindir=/usr/lib/dlna-projection-renderer --datadir=/usr/share/dlna-projection-renderer. The upstream build adds /gmediarender to datadir for icons; verify the compiled data lookup and packaged data paths agree. Verify GStreamer and libupnp enabled. Build dependencies must be declared; runtime library dependencies should use shlibs:Depends and misc:Depends. Review GStreamer runtime plugin requirements.
5. The initial package is engine-only. Do not include services, init scripts, udev rules, conffiles, maintainer hooks or triggers. Do not set Conflicts, Replaces, Breaks or Provides. Do not overwrite /usr/bin/gmediarender, stock data paths, /etc, /opt or any service configuration. No automatic start or migration. Install only the private executable, its private data, and package documentation. Use separate package names and paths for debug symbols.
6. Build in a disposable export with dpkg-buildpackage -b -us -uc -j2, without installing. Check the package metadata and contents; examine generated control scripts, runtime dependencies, binary architecture and data files. Keep package outputs outside Git. Verify the original tree is unchanged.
7. Update docs/DEVELOPMENT.md, README.md and CHANGELOG.md as appropriate. Document the differences between bench versioned executable deployment and the new engine-only package.
8. Run bash -n on scripts, and use the package wrapper after the packaging changes have been reviewed and committed. The wrapper builds the committed tree and checks package name, version, architecture, file paths and absence of lifecycle hooks.
9. Return a concise migration report, file inventory, checks and any outstanding issues. Do not push, install packages, restart services, modify the original tree or use sudo. If sandbox policy blocks an operation, report it.

## Package layout

    /usr/lib/dlna-projection-renderer/gmediarender
    /usr/share/dlna-projection-renderer/gmediarender/
    /usr/share/doc/dlna-projection-renderer/

This does not replace the bench deployment under /opt. Actual package installation and appliance service design require separate acceptance.

## Package build after import and review

    BUILD_JOBS=2 scripts/package.sh v0.4.2

The wrapper refuses to run until adapted Debian source exists. It archives the committed tree to an isolated directory under build/packages/, builds a binary package with the native toolchain, checks the primary package identity and payload, and records hashes and commit provenance. No sudo or installation. A native build is still required; a package hash need not match the versioned bench executable because paths and toolchain flags may differ.

Do not publish a package until native and hardware acceptance are complete. For a failed build, preserve the ignored output directory and inspect its log before retrying.
