#!/usr/bin/env bash
# Runs ON the frontend VM, started by deploy_frontend.sh.
# usage: sudo bash setup.sh <site host> <api url>
set -euo pipefail
HOST=$1; API=$2; SRC=$(cd "$(dirname "$0")" && pwd)
export DEBIAN_FRONTEND=noninteractive
APT="apt-get -o DPkg::Lock::Timeout=300 -yq"
$APT update >/dev/null && $APT install caddy ufw >/dev/null
rm -rf /var/www/soundwave.new && mkdir -p /var/www && cp -r "$SRC/dist" /var/www/soundwave.new
printf 'window.SOUNDWAVE_CONFIG = { name: "SOUNDWAVE", apiUrl: "%s" };\n' "$API" > /var/www/soundwave.new/config.js
rm -rf /var/www/soundwave && mv /var/www/soundwave.new /var/www/soundwave && chmod -R a+rX /var/www/soundwave
sed "s|__HOST__|$HOST|; s|__API__|$API|g" "$SRC/Caddyfile" > /etc/caddy/Caddyfile
ufw allow OpenSSH >/dev/null; ufw allow 80/tcp >/dev/null; ufw allow 443/tcp >/dev/null; ufw --force enable >/dev/null
systemctl enable -q caddy; systemctl restart caddy; echo "frontend is up at https://$HOST"
