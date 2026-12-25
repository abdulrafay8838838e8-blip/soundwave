#!/usr/bin/env bash
# bash deployment/scripts/deploy_frontend.sh USER@FRONTEND_IP https://API_HOST [site host]
set -euo pipefail
[ $# -ge 2 ] || { sed -n 2p "$0"; exit 1; }
cd "$(dirname "$0")/../.."; VM=$1; API=${2%/}; IP=${VM#*@}; HOST=${3:-${IP//./-}.sslip.io}; SSH="ssh ${SW_SSH_OPTS:-}"; T=$(mktemp -d)
R=deployment/release
if [ -f $R/frontend.tgz ] && [ "$(bash deployment/scripts/source_hash.sh frontend)" = "$(cat $R/frontend.hash)" ]; then
  tar -xzf $R/frontend.tgz -C "$T"                  # prebuilt copy, still up to date
else
  (cd frontend && npm ci && env -u VITE_API_URL npm run build) && cp -r frontend/dist "$T/dist"
fi
cp deployment/frontend/setup.sh deployment/frontend/Caddyfile "$T/"
tar -czC "$T" . | $SSH "$VM" 'rm -rf ~/sw && mkdir ~/sw && tar -xzC ~/sw'; rm -rf "$T"
$SSH "$VM" "sudo bash ~/sw/setup.sh '$HOST' '$API'"
