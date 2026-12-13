# DEV-02c migration report

Prepared locally on develop for bronzedragon/dlna-projection-renderer, 2026-12-13. No installation, service changes, live SOAP calls or publication. The original development tree was read only.

## Proposed repository inventory

The 63 proposed files were reviewed for build products and scanned for private addresses, UUIDs, home paths and key markers. No matches were found.

| Location | Contents |
| --- | --- |
| src/ | 15 C files, 16 source headers and Makefile.am. Main program, logging, output and GStreamer, metadata, UPnP services and transport, variables, web server and XML helpers |
| data/ | Makefile.am and both upstream PNG icons |
| Root build inputs | autogen.sh, configure.ac, Makefile.am and upstream Automake support documents including the empty ChangeLog |
| Root notices | AUTHORS, README, NEWS, COPYING and LICENSE |
| patches/ | Six numbered unified diffs in application order, already incorporated |
| tests/ | Three historical Python patch helpers, AVTransport SOAP client and manual navigation regression |
| Project guidance | README.md, AGENTS.md, CHANGELOG.md, .editorconfig, .gitignore and docs/ containing this report, KNOWN_ISSUES.md and upstream-copyright |

The development directory was a configured Debian 0.3-1 ARM64 build. Autoreconf generates configure and Makefile templates. Configure produces config.h and Makefiles. Make generates src/git-version.h and links gmediarender. The import targets native compilation. Debian packaging, distribution scripts, optional environment files and extra upstream guides are outside this inventory. Generated files, executables, objects, packages, snapshots, backups, diagnostics, private configuration and media were excluded.

## Verification

- Compared every imported C file, source header, build input, icon and all six patches byte for byte against the development files. No renderer or build input changes.
- Extracted src/ from gmrender-resurrect_0.3.orig.tar.gz (SHA-256 `dbe0d41b01339a4805fdd0edf914fbc4870dba2eb9c54ad5bf9446ccfd3fa482`) in temporary storage. Applied 0001 through 0006 using GNU patch with -p1 and --fuzz=0. Recursive comparison with src/ found no differences.
- Reversed 0006 through 0004 there and ran all three helpers in order, each with --check and then in application mode. The resulting src/ matched again. Final upnp_transport.c SHA-256 was `0dd9eefbbd31c8637af58898466d9d72ba8a3f2797f10fc5e78b19f9d5d372a5`.
- Rebuilt in a clean temporary copy outside Git on ARM64 with GCC 14.2.0, GLib 2.84.4, GStreamer 1.26.2 and libupnp 1.14.20. GStreamer was enabled. cmp confirmed the entire unstripped executable matched the existing development binary. Both had SHA-256 `73e458afffde6ee3ac7410e4e360e54de07bfcd00596baa51824471601776d5c`.
- make check passed but defines no playback tests. Autoconf warned about obsolete AC_PROG_CC_STDC, AC_HELP_STRING and AC_HEADER_STDC macros. All five Python files passed syntax checks. Offline tests verified missing-setting guards, SOAP request construction with a mocked response and media URL escaping. Hardware acceptance remains pending.

### Reproduce the comparison build

Use the README dependencies plus dpkg-dev on the same Debian toolchain. Run inside a clean export without Git metadata. The upstream version header falls back to 0.3. A checkout with tags visible to git describe or different toolchain versions can produce a different hash.

```sh
set -e
export DEB_BUILD_MAINT_OPTIONS=hardening=+all
export CFLAGS="$(dpkg-buildflags --get CFLAGS)"
export CPPFLAGS="$(dpkg-buildflags --get CPPFLAGS)"
export LDFLAGS="$(dpkg-buildflags --get LDFLAGS)"
./autogen.sh
./configure --prefix=/usr --disable-dependency-tracking
make -j2
make check
sha256sum src/gmediarender
```

## Intentional differences

The root MIT placeholder was replaced with upstream COPYING, also retained under its original name. The upstream README and source notices specify GPL version 2 or later. Debian copyright metadata is preserved separately, including the icon exception.

The SOAP client requires an explicit base URL. Navigation uses environment-provided media URLs and a configurable unit, synthetic item IDs and no fixed clip duration. The renderer already supports runtime UUID and interface selection. Its generic upstream default is unchanged.

The v0.4.2 helper reads the canonical patch from patches/ instead of a duplicate beside the script. The earlier helpers are unchanged. Run helpers only in disposable predecessor trees with a fresh writable parent directory. They create sibling backup and patch directories and refuse existing outputs. Use v0.4.0a for apply-v0.4.1.py, v0.4.1 for apply-v0.4.1a.py and v0.4.1a for apply-v0.4.2.py.
