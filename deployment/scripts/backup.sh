#!/usr/bin/env bash
# Copies all data to your laptop. Stops the server for a few seconds so the copy is consistent.
# usage: bash deployment/scripts/backup.sh ubuntu@BACKEND_IP
set -euo pipefail
OUT="soundwave-backup-$(date +%Y%m%d-%H%M).tgz"
ssh ${SW_SSH_OPTS:-} "$1" 'sudo systemctl stop soundwave; sudo tar -czC /var/lib/soundwave . ; sudo systemctl start soundwave' > "$OUT"
tar -tzf "$OUT" >/dev/null && echo "saved $OUT"
