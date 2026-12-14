# Contributor guidance

## Project and current milestone

This is the renderer engine for a standalone Raspberry Pi DLNA Renderer OS, based on gmrender-resurrect 0.3. Read [ROADMAP.md](ROADMAP.md), [architecture](docs/ARCHITECTURE.md), [transitions](docs/TRANSITIONS.md), [hardware](docs/HARDWARE.md), [acceptance](docs/ACCEPTANCE.md), and [known issues](docs/KNOWN_ISSUES.md) before changing playback.

As of 2026-12-14, v0.4.2s is deployed and passed native compilation, startup readiness, manual navigation and autonomous EOS/repeat-one protocol tests. v0.4.1a remains the fully accepted rollback baseline. Complete remaining hardware checks before release. The earlier intermittent SIGSEGV is deferred and non-blocking by operator decision; suspected network trigger remains unconfirmed.

## Working agreement

- Develop against the already patched source in src/. Preserve upstream headers, notices, and icon permission statement. Keep historical patches immutable, including whitespace and checksums. Do not reapply them to the current tree.
- Use develop for integration, topic branches for larger changes, and reviewed accepted releases for main. Never overwrite another contributor's work. Pull with fast-forward only before starting and review the diff before publication.
- Keep each milestone narrowly scoped. Preserve native DLNA/UPnP behavior, hardware decode, aspect ratio, continuous HDMI and black idle/stop output. No SMB mount, transcoding gateway, cloud dependency or mandatory Home Assistant integration.
- The renderer owns the playlist. Keep standard NextURI priority, repeat-one, stop vs unload semantics and metadata consistent. Future preloading must not consume a playlist entry before commit.
- Treat the transport mutex, GStreamer callbacks and buffer ownership as critical. Review lock ordering, stale events, cancellation and failure paths. Never report an asynchronous playback request as proof of a displayed frame.
- Build in a clean checkout using README.md. Confirm GStreamer is enabled in config.h. Run make check and syntax-check changed Python helpers. Report exactly which checks ran; make check currently does not exercise playback.
- Keep live SOAP tests, installation, service control, deployment, package changes and pushes out of routine verification. Obtain explicit authorization for those operations. Do not bypass sandbox policy; request specific authorized commands or have the operator execute them.
- Keep the original development tree and versioned installed binaries intact. No sudo for ordinary builds. Preserve rollback and gather diagnostics before restarting a failed test process.
- Review untracked files and diffs before publication. This repository is public: exclude private configuration, device identifiers, media, credentials, build products, snapshots and raw diagnostics. Use sanitized summaries for bugs.
- Record behavior changes in CHANGELOG.md and unresolved regressions in docs/KNOWN_ISSUES.md. Distinguish implemented, compiled, automated-test passed, hardware accepted and released. Human visual acceptance cannot be inferred from SOAP results.

## Development handoff

For each task, report the branch and commit, changed files, build/test commands and results, unresolved risks, any required operator action and rollback instructions if deployment is proposed. Keep machine-specific configuration outside Git. Use the repository as the shared record between ChatGPT and local Codex.
