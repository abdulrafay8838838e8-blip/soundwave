#!/usr/bin/env bash
# One-line restart: bash deployment/scripts/restart.sh ubuntu@BACKEND_IP
ssh ${SW_SSH_OPTS:-} "$1" 'sudo systemctl restart soundwave && sleep 2 && curl -fsS http://127.0.0.1:8080/status && echo " restarted"'
