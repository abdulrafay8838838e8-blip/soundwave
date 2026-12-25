#!/usr/bin/env bash
# Runs ON the backend VM (Ubuntu 22.04 or 24.04), started by deploy_backend.sh.
# usage: sudo bash setup.sh <api host> <frontend origin>
set -euo pipefail
HOST=$1; ORIGIN=$2; SRC=$(cd "$(dirname "$0")/../.." && pwd)
export DEBIAN_FRONTEND=noninteractive
apt-get update -q && apt-get install -yq g++ cmake make libssl-dev caddy ufw
id soundwave >/dev/null 2>&1 || useradd --system --home /var/lib/soundwave --shell /usr/sbin/nologin soundwave
install -d -o soundwave -g soundwave -m 700 /var/lib/soundwave
mkdir -p /opt/soundwave
rm -rf /opt/soundwave/backend.new && cp -r "$SRC/backend" /opt/soundwave/backend.new
# A 1 GB machine can run out of memory while compiling, so add swap once.
if [ "$(free -m | awk '/Mem:/{print $2}')" -lt 1900 ] && [ ! -f /swapfile ]; then
  fallocate -l 2G /swapfile && chmod 600 /swapfile && mkswap -q /swapfile && swapon /swapfile && echo '/swapfile none swap sw 0 0' >> /etc/fstab
fi
cmake -S /opt/soundwave/backend.new -B /opt/soundwave/backend.new/build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build /opt/soundwave/backend.new/build -j1
if [ ! -f /etc/soundwave.env ]; then
  read -rp "Admin username: " U </dev/tty; read -rsp "Admin password (8 or more characters): " P </dev/tty; echo
  case "$P" in *\'*|*\\*) echo "Please avoid ' and \\ in the password."; exit 1;; esac
  (umask 077; printf "SOUNDWAVE_HOST=127.0.0.1\nSOUNDWAVE_PORT=8080\nSOUNDWAVE_DATA_DIR=/var/lib/soundwave\nSOUNDWAVE_SEED_DIR=/opt/soundwave/backend/seed\nSOUNDWAVE_QUEUE_CAPACITY=1024\nSOUNDWAVE_FRONTEND_ORIGIN=%s\nSOUNDWAVE_ADMIN_USER=%s\nSOUNDWAVE_ADMIN_PASSWORD='%s'\n" "$ORIGIN" "$U" "$P" > /etc/soundwave.env)
else
  sed -i "s|^SOUNDWAVE_FRONTEND_ORIGIN=.*|SOUNDWAVE_FRONTEND_ORIGIN=$ORIGIN|" /etc/soundwave.env
fi
# Swap in the new build only after it compiled. Data lives in /var/lib/soundwave and is never touched.
systemctl stop soundwave 2>/dev/null || true
rm -rf /opt/soundwave/backend.old; [ -d /opt/soundwave/backend ] && mv /opt/soundwave/backend /opt/soundwave/backend.old
mv /opt/soundwave/backend.new /opt/soundwave/backend
cp "$SRC/deployment/backend/soundwave.service" /etc/systemd/system/soundwave.service
sed "s|__HOST__|$HOST|" "$SRC/deployment/backend/Caddyfile" > /etc/caddy/Caddyfile
ufw allow OpenSSH >/dev/null; ufw allow 80/tcp >/dev/null; ufw allow 443/tcp >/dev/null; ufw --force enable >/dev/null
systemctl daemon-reload; systemctl enable -q soundwave caddy; systemctl restart soundwave caddy
sleep 2; curl -fsS http://127.0.0.1:8080/status && echo " backend is up"
