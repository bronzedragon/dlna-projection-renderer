# Contributor guidance

- Develop against the already patched source in src/. Preserve upstream headers, notices and the icon permission statement. Keep the historical patches immutable.
- Read docs/KNOWN_ISSUES.md before changing playback. Keep hardware acceptance and deployment status separate from compilation results.
- Build in a clean checkout using README.md. Confirm GStreamer is enabled in config.h. Run make check and syntax-check changed Python helpers. Report exactly which checks ran.
- Keep live SOAP tests, installation, service control, deployment and pushes out of routine verification. Obtain explicit authorization for those operations.
- Review untracked files and diffs before publication. Exclude private configuration, device identifiers, media, credentials, build products, snapshots and raw diagnostics. Use sanitized summaries for bugs.
- Record behavior changes in CHANGELOG.md and unresolved regressions in docs/KNOWN_ISSUES.md.
