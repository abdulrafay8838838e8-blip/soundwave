#!/usr/bin/env bash
# From your laptop: bash deployment/scripts/deploy_backend.sh ubuntu@BACKEND_IP https://FRONTEND_HOST [api host]
set -euo pipefail
[ $# -ge 2 ] || { sed -n 2p "$0"; exit 1; }
cd "$(dirname "$0")/../.."; VM=$1; ORIGIN=${2%/}; IP=${VM#*@}; HOST=${3:-${IP//./-}.sslip.io}
tar -cz --exclude='build*' --exclude=data --exclude=tests/doubles backend deployment | ssh "$VM" 'rm -rf ~/sw && mkdir ~/sw && tar -xzC ~/sw'
ssh -t "$VM" "sudo bash ~/sw/deployment/backend/setup.sh '$HOST' '$ORIGIN'"
echo "API: https://$HOST/status"
