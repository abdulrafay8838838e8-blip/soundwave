# Putting SOUNDWAVE on two machines

You need two Ubuntu 24.04 VMs with different public IPs. The smallest size works for both (1 GB RAM); choose 2 GB for the backend if you can. Azure for Students, AWS, GCP and DigitalOcean all fit.

**Not tested on real VMs yet.** The scripts and web server settings were checked, but nobody has run them on a cloud account. Do this at least a week before the demo.

## 1. Create the VMs

- Sign in with an SSH key, not a password.
- In the cloud firewall, open ports 22, 80 and 443 on both. Nothing else: port 8080 stays private behind HTTPS.
- Give both a **static** IP, or it may change when the VM restarts.

## 2. Work out the two addresses

HTTPS needs a name, not a bare IP. The free service sslip.io turns an IP into one: `20.30.40.50` becomes `20-30-40-50.sslip.io`. If the certificate fails because too many people used sslip.io that week, get a free name from DuckDNS and pass it as the third argument.

## 3. Deploy (from your laptop, in WSL or Git Bash)

```bash
bash deployment/scripts/deploy_backend.sh  ubuntu@20.30.40.50 https://20-30-40-60.sslip.io
bash deployment/scripts/deploy_frontend.sh ubuntu@20.30.40.60 https://20-30-40-50.sslip.io
```

The first run asks you to choose an admin name and password. It compiles on the VM, which takes several minutes on a small one. The same commands update the app later; data in `/var/lib/soundwave` is never touched.

## 4. Load the music

Sign in as the admin, then Admin, Catalogue, Import catalogue.

## 5. Check it

- `https://BACKEND/status` answers `"ok": true`.
- The site works on ITU Wi-Fi **and** on mobile data.
- Create an account, restart with `restart.sh`, and sign in again.
- `curl http://BACKEND_IP:8080/status` from your laptop must fail.
- From the backend VM: `sudo -u soundwave SOUNDWAVE_DATA_DIR=/var/lib/soundwave /opt/soundwave/backend/build/soundwave_cli files`

## When something is wrong

| You see | Do this |
|---|---|
| "Can't reach the server" on the site | Check `/status`. Then check the origin given to `deploy_backend.sh` matches the site's address exactly, with `https://` and no slash at the end |
| No certificate | `sudo journalctl -u caddy -n 50`. Ports 80 and 443 must be open in the cloud firewall as well |
| Backend won't start | `sudo journalctl -u soundwave -n 50`. It names the file or setting |
| A data file is damaged | `sudo systemctl stop soundwave`, run `soundwave_cli rebuild` as the soundwave user, then start it |

**Restart:** `bash deployment/scripts/restart.sh ubuntu@BACKEND_IP`. **Backup:** `bash deployment/scripts/backup.sh ubuntu@BACKEND_IP`. Take a backup before the demo. The service starts by itself after a crash or reboot.
