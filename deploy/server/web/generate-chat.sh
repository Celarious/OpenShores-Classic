#!/usr/bin/env bash
# Polls AuServerStatus -c and merges the latest galactic chat messages into
# the shared web-reports volume, retaining the last GALACTIC_CHAT_MAX_MESSAGES.
set -euo pipefail

reports=/var/lib/openshores/reports
mkdir -p "$reports/chat"
exec 9>"$reports/.chat.lock"
flock -n 9 || { echo 'Galactic chat refresh is already running.' >&2; exit 1; }

exec /usr/bin/php-cgi -q /opt/openshores/bin/generate-chat.php
