#!/usr/bin/env bash
# Runs ON the backend VM (Ubuntu 24.04), started by deploy_backend.sh.
# usage: sudo bash setup.sh <api host> <frontend origin>
set -euo pipefail
HOST=$1; ORIGIN=$2; SRC=$(cd "$(dirname "$0")/../.." && pwd)
export DEBIAN_FRONTEND=noninteractive
APT="apt-get -o DPkg::Lock::Timeout=300 -yq"      # a new VM may still be running its own updates
echo "[1/4] Installing packages"
$APT update >/dev/null && $APT install caddy curl ufw libssl3t64 >/dev/null 2>&1 || $APT install caddy curl ufw >/dev/null
id soundwave >/dev/null 2>&1 || useradd --system --home /var/lib/soundwave --shell /usr/sbin/nologin soundwave
install -d -o soundwave -g soundwave -m 700 /var/lib/soundwave
mkdir -p /opt/soundwave
rm -rf /opt/soundwave/backend.new && cp -r "$SRC/backend" /opt/soundwave/backend.new
NEW=/opt/soundwave/backend.new/build; mkdir -p "$NEW"
echo "[2/4] Putting the server in place"
if [ -f "$SRC/deployment/release/backend.tgz" ] && [ "$(bash "$SRC/deployment/scripts/source_hash.sh" backend)" = "$(cat "$SRC/deployment/release/backend.hash")" ] \
   && tar -xzf "$SRC/deployment/release/backend.tgz" -C "$NEW" && "$NEW/soundwave_cli" structures >/dev/null 2>&1; then
  echo "      using the prebuilt server"
else
  echo "      compiling it here, which takes 10 to 20 minutes on a small VM"
  rm -rf "$NEW"; $APT install g++ cmake make libssl-dev >/dev/null
  # A 1 GB machine can run out of memory while compiling, so add swap once.
  if [ "$(free -m | awk '/Mem:/{print $2}')" -lt 1900 ] && [ ! -f /swapfile ]; then
    fallocate -l 2G /swapfile && chmod 600 /swapfile && mkswap /swapfile >/dev/null && swapon /swapfile && echo '/swapfile none swap sw 0 0' >> /etc/fstab
  fi
  cmake -S /opt/soundwave/backend.new -B "$NEW" -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build "$NEW" -j1 --target soundwave_server soundwave_cli soundwave_import
fi
echo "[3/4] Writing settings"
if [ ! -f /etc/soundwave.env ]; then
  ADMIN="$SRC/admin.env"                          # two lines, user then password, sent by the deploy script
  if [ -f "$ADMIN" ]; then { read -r U; read -r P; } < "$ADMIN"
  else read -rp "Admin username: " U </dev/tty; read -rsp "Admin password (8 or more characters): " P </dev/tty; echo; fi
  [[ $U =~ ^[a-z0-9_.]{3,24}$ ]] || { echo "The admin username must be 3 to 24 lower-case letters, numbers, dots or underscores."; exit 1; }
  [ ${#P} -ge 8 ] || { echo "The admin password needs at least 8 characters."; exit 1; }
  case "$P" in *\'*|*\\*) echo "Please avoid ' and \\ in the password."; exit 1;; esac
  (umask 077; printf "SOUNDWAVE_HOST=127.0.0.1\nSOUNDWAVE_PORT=8080\nSOUNDWAVE_DATA_DIR=/var/lib/soundwave\nSOUNDWAVE_SEED_DIR=/opt/soundwave/backend/seed\nSOUNDWAVE_QUEUE_CAPACITY=1024\nSOUNDWAVE_FRONTEND_ORIGIN=%s\nSOUNDWAVE_ADMIN_USER=%s\nSOUNDWAVE_ADMIN_PASSWORD='%s'\n" "$ORIGIN" "$U" "$P" > /etc/soundwave.env)
else
  sed -i "s|^SOUNDWAVE_FRONTEND_ORIGIN=.*|SOUNDWAVE_FRONTEND_ORIGIN=$ORIGIN|" /etc/soundwave.env
fi
rm -f "$SRC/admin.env"
echo "[4/4] Starting"
# Swap in the new build only after it compiled. Data lives in /var/lib/soundwave and is never touched.
systemctl stop soundwave 2>/dev/null || true
rm -rf /opt/soundwave/backend.old; [ -d /opt/soundwave/backend ] && mv /opt/soundwave/backend /opt/soundwave/backend.old
mv /opt/soundwave/backend.new /opt/soundwave/backend
# First run: load the 40 demo songs while the server is stopped.
if [ ! -f /var/lib/soundwave/songs.bin ]; then
  (set -a; . /etc/soundwave.env; set +a; setpriv --reuid=soundwave --regid=soundwave --clear-groups /opt/soundwave/backend/build/soundwave_import 2>/dev/null)
fi
cp "$SRC/deployment/backend/soundwave.service" /etc/systemd/system/soundwave.service
sed "s|__HOST__|$HOST|" "$SRC/deployment/backend/Caddyfile" > /etc/caddy/Caddyfile
ufw allow OpenSSH >/dev/null; ufw allow 80/tcp >/dev/null; ufw allow 443/tcp >/dev/null; ufw --force enable >/dev/null
systemctl daemon-reload; systemctl enable -q soundwave caddy; systemctl restart soundwave caddy
for _ in $(seq 20); do curl -fsS http://127.0.0.1:8080/status 2>/dev/null && { echo " backend is up"; exit 0; }; sleep 1; done
echo "The server did not start. Last lines of its log:"; journalctl -u soundwave -n 20 --no-pager; exit 1
