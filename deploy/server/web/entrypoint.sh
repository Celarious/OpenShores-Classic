#!/usr/bin/env bash
set -euo pipefail

# Debian's Apache configuration obtains its runtime paths and worker user here.
set +u
. /etc/apache2/envvars
set -u

mkdir -p "$APACHE_RUN_DIR" "$APACHE_LOCK_DIR" /run/php /var/lib/openshores/news
chown root:www-data /run/php
chmod 0755 /run/php
chown www-data:www-data /var/lib/openshores/news
# A stopped container may leave its PID file or socket behind when restarted.
rm -f "$APACHE_PID_FILE" /run/php/php-fpm.sock

fpm_pid=""
apache_pid=""

shutdown_services() {
    if [[ -n "$apache_pid" ]]; then
        kill -TERM "$apache_pid" 2>/dev/null || true
    fi
    if [[ -n "$fpm_pid" ]]; then
        kill -TERM "$fpm_pid" 2>/dev/null || true
    fi
    wait ${apache_pid:+"$apache_pid"} ${fpm_pid:+"$fpm_pid"} 2>/dev/null || true
    exit 0
}

trap shutdown_services TERM INT

/usr/sbin/php-fpm --nodaemonize &
fpm_pid=$!

for _ in $(seq 1 50); do
    if [[ -S /run/php/php-fpm.sock ]]; then
        break
    fi
    if ! kill -0 "$fpm_pid" 2>/dev/null; then
        echo "php-fpm exited before creating /run/php/php-fpm.sock" >&2
        wait "$fpm_pid" || exit $?
        exit 1
    fi
    sleep 0.1
done

if [[ ! -S /run/php/php-fpm.sock ]]; then
    echo "Timed out waiting for /run/php/php-fpm.sock" >&2
    kill -TERM "$fpm_pid" 2>/dev/null || true
    wait "$fpm_pid" 2>/dev/null || true
    exit 1
fi

/usr/sbin/apache2 -D FOREGROUND &
apache_pid=$!

status=0
wait -n "$fpm_pid" "$apache_pid" || status=$?
kill -TERM "$apache_pid" "$fpm_pid" 2>/dev/null || true
wait "$apache_pid" "$fpm_pid" 2>/dev/null || true
exit "${status:-1}"
