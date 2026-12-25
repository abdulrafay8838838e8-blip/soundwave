#!/usr/bin/env bash
# Prints a fingerprint of the backend or frontend source, so a prebuilt copy is used only while it matches.
# usage: source_hash.sh backend|frontend
set -euo pipefail
cd "$(dirname "$0")/../.."
case $1 in
  backend) P="backend/src backend/include backend/CMakeLists.txt";;
  frontend) P="frontend/src frontend/public frontend/index.html frontend/package-lock.json frontend/vite.config.js";;
esac
find $P -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -c1-16
