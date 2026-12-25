#!/usr/bin/env bash
# In Azure Cloud Shell: bash deployment/azure/backup.sh
# Saves all accounts, songs and messages to one file and offers it as a download.
set -euo pipefail
cd "$(dirname "$0")/../.."; KEY=$HOME/.ssh/soundwave
IP=$(az network public-ip show -g soundwave -n sw-backend-ip --query ipAddress -o tsv)
if [ ! -f "$KEY" ]; then   # Cloud Shell forgot the old key: make one and give it to the machine
  mkdir -p ~/.ssh; ssh-keygen -q -t ed25519 -N '' -f "$KEY"
  az vm user update -g soundwave -n sw-backend -u azureuser --ssh-key-value "$(cat "$KEY.pub")" -o none
fi
export SW_SSH_OPTS="-i $KEY -o StrictHostKeyChecking=accept-new -o LogLevel=ERROR"
bash deployment/scripts/backup.sh "azureuser@$IP"
F=$(ls -t soundwave-backup-*.tgz | head -1); command -v download >/dev/null && download "$F" || echo "It's in $PWD/$F"
