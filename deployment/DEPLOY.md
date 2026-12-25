# Putting SOUNDWAVE on two machines

## Azure, the easy way

Follow `documentation/SOUNDWAVE Deployment Guide.pdf`. The heart of it is one line in [Azure Cloud Shell](https://shell.azure.com):

```bash
bash deployment/azure/deploy.sh
```

Run the same line again to update the app or to carry on after an interruption. What it does:

1. Asks Azure which regions your account allows. Student accounts get about five, different for each account.
2. Tries small VM sizes there, free ones first, until Azure accepts one for each machine.
3. Gives both a fixed IP and a free `cloudapp.azure.com` name, and opens ports 22, 80 and 443 only.
4. Installs the server on one and the site on the other, with HTTPS, and loads the demo songs.
5. Checks both from the outside and prints the addresses. They are also saved in `~/soundwave-addresses.txt`.

**Tested so far:** a full rehearsal on one Ubuntu 24.04 computer with a pretend Azure. Every `az` command was checked by the real Azure CLI, and the setup scripts, HTTPS, sign-in, music and a second run all worked. It has not yet run on a real Azure account.

## Any other cloud

Create two Ubuntu 24.04 (x64) VMs with fixed IPs and your SSH key, and open ports 22, 80 and 443. Then from WSL, macOS or Linux:

```bash
bash deployment/scripts/deploy_backend.sh  ubuntu@BACKEND_IP  https://FRONTEND-IP-WITH-DASHES.sslip.io
bash deployment/scripts/deploy_frontend.sh ubuntu@FRONTEND_IP https://BACKEND-IP-WITH-DASHES.sslip.io
```

HTTPS needs a name, and sslip.io turns an IP into one: `20.30.40.50` becomes `20-30-40-50.sslip.io`. If you have your own domain, give it as the third argument.

## Afterwards

| Task | How |
|---|---|
| Restart the server | on Azure `az vm restart -g soundwave -n sw-backend`; anywhere `bash deployment/scripts/restart.sh USER@BACKEND_IP` |
| Update the app | run the deploy command again; data in `/var/lib/soundwave` is never touched |
| Back up the data | on Azure `bash deployment/azure/backup.sh`; anywhere `bash deployment/scripts/backup.sh USER@BACKEND_IP` |
| Read the server's log | on the backend VM: `sudo journalctl -u soundwave -n 50` |
| Repair damaged files | stop the service, run `soundwave_cli rebuild` as the soundwave user, start it |
| Delete everything on Azure | `az group delete --name soundwave` |

From Azure Cloud Shell, add this before `restart.sh` or `backup.sh`: `export SW_SSH_OPTS="-i ~/.ssh/soundwave"`, and use `azureuser@` with the IP.
