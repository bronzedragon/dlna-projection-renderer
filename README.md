# DLNA Projection Renderer

Headless Raspberry Pi video renderer based on [gmrender-resurrect 0.3](https://github.com/hzeller/gmrender-resurrect). It uses libupnp for control and GStreamer for playback.

**v0.4.1a is the accepted deployment.** This tree contains v0.4.2 with indexed playlist navigation. It builds on ARM64. Deployment and hardware acceptance are pending. An [intermittent segmentation fault](docs/KNOWN_ISSUES.md) remains open.

## Build from a clean checkout

On Debian, the build uses build-essential, autoconf, automake, pkg-config, libglib2.0-dev, libgstreamer1.0-dev and libupnp-dev. Install runtime GStreamer plugins appropriate to your media separately. All six patches are already applied.

```sh
pkg-config --modversion glib-2.0 gthread-2.0 gstreamer-1.0 libupnp &&
./autogen.sh &&
./configure --prefix=/usr &&
make &&
make check
```

The executable is `src/gmediarender`. The build does not install it. Check dependencies first because configure can silently omit GStreamer. See the [migration report](docs/MIGRATION.md) for the exact ARM64 build flags and patch history.

For guarded, commit-specific builds and operator-authorized deployment/rollback, see [development operations](docs/DEVELOPMENT.md). The [engine-only Debian package](docs/PACKAGING.md) uses private paths under `/usr` and leaves the versioned `/opt` deployment and service untouched. Live lifecycle validation is pending.

## Local configuration and manual testing

Keep device settings outside Git. Supply a unique stable UUID using `--uuid "$RENDERER_UUID"`, a network interface using `--interface-name "$RENDERER_INTERFACE"` and a port using `--port "$RENDERER_PORT"` when launching the renderer. These are shell substitutions for command-line options.

The Python 3 SOAP utilities use the standard library. Set `RENDERER_URL` to the renderer base URL including port, for example `http://renderer.example:49494`. The client appends `/upnp/control/rendertransport1`. A read-only query from the repository root is

```sh
python3 tests/avtransport.py GetTransportInfo
```

**The navigation test changes playback and clears the playlist.** Only run it on an idle, authorized test device with competing automations disabled. Use the local systemd host for the target renderer. Export `MEDIA_URL_A`, `MEDIA_URL_B` and `MEDIA_URL_C` as three distinct reachable MP4 URLs with enough playback time for manual navigation. Override `RENDERER_SERVICE` if the unit differs from `projection-renderer.service`.

```sh
python3 tests/test-v0.4.2-navigation.py
```

Success leaves the device idle. Failure leaves state intact for inspection. Keep output private.

## License and attribution

GPL-2.0-or-later. See [LICENSE](LICENSE), [AUTHORS](AUTHORS), the [upstream notices](README) and [Debian copyright metadata](docs/upstream-copyright). The two icons are copyright © 2005 Ivo Clarysse and retain their separate permissive notice in the upstream README.
