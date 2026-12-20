#!/bin/sh
set -e

# Ensure persistent volume mounts (e.g., Fly.io ext4 volumes) are writable by `airami`.
if [ -d /data ] && [ "$(id -u)" = "0" ]; then
    chown -R airami:airami /data
    exec gosu airami "$@"
fi

exec "$@"
