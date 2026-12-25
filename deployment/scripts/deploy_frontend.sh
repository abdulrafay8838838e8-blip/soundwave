#!/usr/bin/env bash
# From your laptop: bash deployment/scripts/deploy_frontend.sh ubuntu@FRONTEND_IP https://API_HOST [site host]
set -euo pipefail
[ $# -ge 2 ] || { sed -n 2p "$0"; exit 1; }
cd "$(dirname "$0")/../.."; VM=$1; API=${2%/}; IP=${VM#*@}; HOST=${3:-${IP//./-}.sslip.io}
(cd frontend && npm ci && npm run build)
tar -cz -C deployment/frontend setup.sh Caddyfile -C ../../frontend dist | ssh "$VM" 'rm -rf ~/sw && mkdir ~/sw && tar -xzC ~/sw'
ssh -t "$VM" "sudo bash ~/sw/setup.sh '$HOST' '$API'"
