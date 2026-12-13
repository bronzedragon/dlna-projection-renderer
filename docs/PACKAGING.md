# DEV-04b — Debian packaging restoration

## Migration record

The source was the local Debian gmrender-resurrect 0.3-1 tree under
`gmrender-resurrect-0.3/debian/`. The [Debian source reference](https://sources.debian.org/src/gmrender-resurrect/0.3-1/)
identifies the original package maintained by Tobias Frost.

- Kept `clean` and `source/format`. Preserved the original changelog byte for byte as `debian/gmrender-resurrect.changelog` and retained the license and icon notices in `copyright`.
- Adapted `control` and `rules`, retaining debhelper compatibility level 13, Autotools and hardening. The new `changelog` starts at `0.4.2-1` (UNRELEASED). Source and binary share the name `dlna-projection-renderer`. The source already includes all six project patches. There is no quilt series.
- Omitted stock defaults, init script, manpage list, NEWS, docs list, gbp, CI, watch and upstream metadata. Excluded debhelper state, autoreconf inventories, staging tree, logs, files list and substvars.

The package requires GStreamer base for playbin and good for HTTP and common demuxers. The recommended GL plugin supplies glimagesink for the bench profile. Bad and ugly plugins are optional for additional formats. Hardware decoder availability and plugin selection require target testing. Debhelper derives linked library dependencies.

## Package layout

    /usr/lib/dlna-projection-renderer/gmediarender
    /usr/share/dlna-projection-renderer/gmediarender/
    /usr/share/doc/dlna-projection-renderer/

This does not replace the bench deployment under /opt. Actual package installation and appliance service design require separate acceptance.

## Package build

    BUILD_JOBS=2 scripts/package.sh v0.4.2

The wrapper archives the committed tree to an isolated directory under build/packages/, builds a binary package with the native toolchain, checks the primary package identity and payload, and records hashes and commit provenance. No sudo or installation. A package hash need not match the versioned bench executable because paths and toolchain flags may differ.

Do not publish a package until native and hardware acceptance are complete. For a failed build, preserve the ignored output directory and inspect its log before retrying.

## Native validation on 2026-12-13

The wrapper passed on ARM64 at `16c7aa4` using `dpkg-buildpackage -b -us -uc -j2`. Both feature defines were present in config.h. The AArch64 executable embeds the packaged icon directory. Both PNGs retained their image data, with only the 128px timestamp changed. The separate `dlna-projection-renderer-dbgsym` package matches the executable build ID. Both control archives contained only control and md5sums. The original local source tree's file checksums matched before and after the build.

Autoconf warned about obsolete macros. dpkg-shlibdeps warned about the libc6 loader diversion on the merged /usr system. The generated dependencies cover the executable's direct shared libraries. Installation, playback and hardware acceptance remain pending.
