#!/usr/bin/env bash
# Builds the copies the VMs run, so they don't have to compile anything. Run it on Ubuntu 24.04
# after ANY change to backend/ or frontend/, and commit deployment/release.
set -euo pipefail
cd "$(dirname "$0")/../.."; R=$PWD/deployment/release; B=$(mktemp -d)
cmake -S backend -B "$B" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$B" -j"$(nproc)" --target soundwave_server soundwave_cli soundwave_import
strip "$B"/soundwave_{server,cli,import}
tar -czf "$R/backend.tgz" -C "$B" soundwave_server soundwave_cli soundwave_import
(cd frontend && npm ci --silent && env -u VITE_API_URL npm run build)
tar -czf "$R/frontend.tgz" -C frontend dist
bash deployment/scripts/source_hash.sh backend > "$R/backend.hash"; bash deployment/scripts/source_hash.sh frontend > "$R/frontend.hash"
rm -rf "$B"; ls -la "$R"
