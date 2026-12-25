#!/usr/bin/env bash
# bash deployment/scripts/deploy_backend.sh USER@BACKEND_IP https://FRONTEND_HOST [api host]
# First run: set SW_ADMIN_USER and SW_ADMIN_PASSWORD, or type them when asked. Safe to run again to update.
set -euo pipefail
[ $# -ge 2 ] || { sed -n 2p "$0"; exit 1; }
cd "$(dirname "$0")/../.."; VM=$1; ORIGIN=${2%/}; IP=${VM#*@}; HOST=${3:-${IP//./-}.sslip.io}; SSH="ssh ${SW_SSH_OPTS:-}"
tar -cz --exclude='backend/build*' --exclude=backend/data --exclude=deployment/release/frontend.tgz backend deployment | $SSH "$VM" 'rm -rf ~/sw && mkdir -m 700 ~/sw && tar -xzC ~/sw'
if [ -n "${SW_ADMIN_USER:-}" ]; then
  printf '%s\n%s\n' "$SW_ADMIN_USER" "$SW_ADMIN_PASSWORD" | $SSH "$VM" 'umask 077; cat > ~/sw/admin.env'
  $SSH "$VM" "sudo bash ~/sw/deployment/backend/setup.sh '$HOST' '$ORIGIN'"
else
  $SSH -t "$VM" "sudo bash ~/sw/deployment/backend/setup.sh '$HOST' '$ORIGIN'"
fi
