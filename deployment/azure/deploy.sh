#!/usr/bin/env bash
# Creates both machines on Azure and puts SOUNDWAVE on them. Run it in Azure Cloud Shell (Bash):
#   bash deployment/azure/deploy.sh
# Run the same line again to update the app, or to carry on after an interruption: it keeps the
# machines and data that exist. Remove everything with:  az group delete --name soundwave
set -euo pipefail
cd "$(dirname "$0")/../.."
G=soundwave; USER_VM=azureuser; KEY=$HOME/.ssh/soundwave; LOG=/tmp/soundwave-azure.log; : > $LOG
say() { printf '\n== %s\n' "$*"; }
die() { printf '\nSTOPPED: %s\n' "$*" >&2; exit 1; }
SW_SSH_OPTS="-i $KEY -o StrictHostKeyChecking=accept-new -o ConnectTimeout=10 -o ServerAliveInterval=20 -o LogLevel=ERROR"; export SW_SSH_OPTS

command -v az >/dev/null || die "the Azure tool 'az' isn't here. Open https://shell.azure.com, choose Bash, and run this there."
SUB=$(az account show --query name -o tsv 2>>$LOG) || die "you're not signed in to Azure. Run: az login"
say "Using the subscription: $SUB"
[ -f "$KEY" ] || { mkdir -p ~/.ssh; ssh-keygen -q -t ed25519 -N '' -f "$KEY"; }

exists() { az vm show -g $G -n "$1" -o none 2>>$LOG; }
if ! exists sw-backend; then
  if [ -z "${SW_ADMIN_USER:-}" ]; then
    echo; echo "Choose the admin account for your site. Write it down."
    read -rp "Admin username (lower-case letters and numbers): " SW_ADMIN_USER
    while :; do read -rsp "Admin password (8 or more characters): " SW_ADMIN_PASSWORD; echo; read -rsp "Same password again: " again; echo
      [ "$SW_ADMIN_PASSWORD" = "$again" ] && [ ${#SW_ADMIN_PASSWORD} -ge 8 ] && break; echo "They don't match, or it's too short. Try again."; done
  fi
fi
[[ -z "${SW_ADMIN_USER:-}" || $SW_ADMIN_USER =~ ^[a-z0-9_.]{3,24}$ ]] || die "the admin username must be 3 to 24 lower-case letters, numbers, dots or underscores."
case "${SW_ADMIN_PASSWORD:-}" in *\'*|*\\*) die "please avoid ' and \\ in the password.";; esac
export SW_ADMIN_USER=${SW_ADMIN_USER:-} SW_ADMIN_PASSWORD=${SW_ADMIN_PASSWORD:-}

# Student subscriptions may only use a few regions, different for each account. Ask which ones.
REGIONS=$(az policy assignment list --query "[].parameters.listOfAllowedLocations.value[]" -o tsv 2>>$LOG | sort -u || true)
[ -n "$REGIONS" ] || REGIONS="uaenorth centralindia southeastasia westeurope eastus"
NEAR="uaenorth qatarcentral centralindia southindia westindia southeastasia italynorth polandcentral germanywestcentral switzerlandnorth francecentral austriaeast swedencentral spaincentral westeurope northeurope uksouth norwayeast"
ORDER=""; for r in $NEAR; do for a in $REGIONS; do [ "$r" = "$a" ] && ORDER="$ORDER $r"; done; done
for a in $REGIONS; do case " $ORDER " in *" $a "*) ;; *) ORDER="$ORDER $a";; esac; done
for p in Microsoft.Compute Microsoft.Network; do   # a brand-new account has these switched off
  [ "$(az provider show -n $p --query registrationState -o tsv 2>>$LOG)" = Registered ] || { echo "switching on $p (a minute or two)"; az provider register -n $p --wait -o none 2>>$LOG || true; }
done
az group show -n $G -o none 2>>$LOG || az group create -n $G -l "$(echo $ORDER | cut -d' ' -f1)" -o none

make_vm() {   # name, address prefix, sizes to try (free ones first)
  local name=$1 prefix=$2 r s label; shift 2
  if exists "$name"; then echo "$name already exists, keeping it"; return; fi
  for r in $ORDER; do for s in "$@"; do
    echo "trying $s in $r"
    label="$prefix-$(tr -dc a-z0-9 </dev/urandom 2>/dev/null | head -c 6 || true)"
    if az vm create -g $G -n "$name" -l "$r" --size "$s" --image Canonical:ubuntu-24_04-lts:server:latest \
        --admin-username $USER_VM --ssh-key-values "$KEY.pub" --public-ip-address "$name-ip" --public-ip-address-allocation static \
        --public-ip-sku Standard --public-ip-address-dns-name "$label" --nsg "$name-nsg" --nsg-rule SSH \
        --os-disk-size-gb 64 --storage-sku Premium_LRS -o none 2>>$LOG; then
      echo "created $name ($s in $r)"; ORDER="$r $ORDER"; return
    fi
    # Clear whatever a failed attempt left behind, so the next one starts clean.
    exists "$name" && az vm delete -g $G -n "$name" --yes -o none 2>>$LOG || true
    az network nic delete -g $G -n "${name}VMNic" -o none 2>>$LOG || true
    az network public-ip delete -g $G -n "$name-ip" -o none 2>>$LOG || true
    az network vnet delete -g $G -n "${name}VNET" -o none 2>>$LOG || true
    az network nsg delete -g $G -n "$name-nsg" -o none 2>>$LOG || true
  done; done
  grep -hoE "(Code|Message): .{0,200}" $LOG | tail -4 >&2 || true
  die "Azure refused every size in every region your account allows. The reasons are above; the full log is $LOG."
}
say "Creating the two machines (a few minutes)"
# Each free size has its own monthly hours, so the machines try different sizes first.
make_vm sw-backend  soundwave-api Standard_B2ats_v2 Standard_B2ts_v2 Standard_B1s Standard_B2als_v2 Standard_B1ms
make_vm sw-frontend soundwave     Standard_B2ts_v2 Standard_B2ats_v2 Standard_B1s Standard_B2als_v2 Standard_B1ms
for n in sw-backend sw-frontend; do az network nsg rule create -g $G --nsg-name $n-nsg -n web --priority 900 --access Allow --protocol Tcp --direction Inbound --destination-port-ranges 80 443 -o none 2>>$LOG || die "couldn't open the web ports on $n. See $LOG."; done

get() { az network public-ip show -g $G -n "$1-ip" --query "$2" -o tsv; }
B_IP=$(get sw-backend ipAddress); F_IP=$(get sw-frontend ipAddress); B_HOST=$(get sw-backend dnsSettings.fqdn); F_HOST=$(get sw-frontend dnsSettings.fqdn)
[ -n "$B_IP" ] && [ -n "$F_IP" ] && [ -n "$B_HOST" ] && [ -n "$F_HOST" ] || die "Azure didn't return the machines' addresses. Wait a minute and run this again."

wait_ssh() {  # vm name, ip
  local i; ssh-keygen -R "$2" >/dev/null 2>&1 || true
  for i in $(seq 30); do
    ssh $SW_SSH_OPTS -o BatchMode=yes $USER_VM@"$2" true 2>>$LOG && return
    # Cloud Shell forgets files between visits. If our key is new, give the machine the new one.
    [ "$i" = 4 ] && { echo "adding this Cloud Shell's key to $1"; az vm user update -g $G -n "$1" -u $USER_VM --ssh-key-value "$(cat "$KEY.pub")" -o none 2>>$LOG || true; }
    sleep 6
  done; die "couldn't reach $1 at $2. Is it running? Check it in the portal, then run this again."
}
say "Waiting for the machines to answer"; wait_ssh sw-backend "$B_IP"; wait_ssh sw-frontend "$F_IP"

say "Setting up the backend"; bash deployment/scripts/deploy_backend.sh $USER_VM@"$B_IP" "https://$F_HOST" "$B_HOST"
say "Setting up the frontend"; bash deployment/scripts/deploy_frontend.sh $USER_VM@"$F_IP" "https://$B_HOST" "$F_HOST"

say "Checking from the outside (certificates can take a minute)"
check() { local i; for i in $(seq 24); do curl -fsS -m 10 -o /dev/null "$1" 2>>$LOG && { echo "ok  $1"; return; }; sleep 5; done; echo "NOT YET  $1"; BAD=1; }
BAD=; check "https://$B_HOST/status"; check "https://$F_HOST/"
curl -fsS -m 10 -D - -o /dev/null -H "Origin: https://$F_HOST" "https://$B_HOST/status" 2>>$LOG | grep -qi "access-control-allow-origin: https://$F_HOST" && echo "ok  the site is allowed to use the API" || { echo "NOT YET  the API doesn't accept the site's address"; BAD=1; }
cat <<END | tee ~/soundwave-addresses.txt

==============================================================
 Your site:     https://$F_HOST
 Your API:      https://$B_HOST/status
 Frontend IP:   $F_IP        Backend IP: $B_IP
 Restart line:  az vm restart -g $G -n sw-backend
==============================================================
END
[ -z "$BAD" ] || die "something above isn't ready. Wait five minutes and run the same line again."
