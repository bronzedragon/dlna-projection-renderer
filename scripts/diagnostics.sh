#!/usr/bin/env bash
source "$(dirname -- "$0")/common.sh"
[[ $# -eq 0 ]] || die "Usage: scripts/diagnostics.sh"
printf 'Kernel: %s\n' "$(uname -r)"
printf 'GStreamer: '
gst-inspect-1.0 --version | head -n 1
free -m
printf '\nService summary:\n'
"$ROOT/scripts/status.sh" || printf 'Service status incomplete; investigate locally.\n'
printf '\nCore diagnostics policy:\n'
systemctl show "$SERVICE" -p LimitCORE -p Restart
printf '\nRaw logs and core files are intentionally omitted. Inspect locally with journalctl and GDB; redact before publishing.\n'
