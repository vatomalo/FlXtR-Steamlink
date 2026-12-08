#!/usr/bin/env bash
# Build and (re)start the karaoke guide service on SkyLoft (tools/karaoke_guides.py).
# Docker restarts it after a reboot. Listens on SkyLoft's Tailscale address only.
# Optional community charts: put {"user": "...", "password": "..."} for
# https://usdb.animux.de in $data/usdb.json (mode 600).
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
data=${FLXTR_KARAOKE_GUIDES_DATA:-/opt/dockers/storage/karaoke-guides}
listen=${FLXTR_KARAOKE_GUIDES_LISTEN:-100.69.7.81:43940}
mkdir -p "$data"
docker build -q -f "$repo/Dockerfile.karaoke-guides" -t flxtr-karaoke-guides:local "$repo" >/dev/null
docker rm -f flxtr-karaoke-guides >/dev/null 2>&1 || true
docker run -d --name flxtr-karaoke-guides --restart unless-stopped --network host \
    --cpus=24 --memory=8g --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$data:/data" flxtr-karaoke-guides:local --listen "$listen" >/dev/null
echo "Karaoke guides: http://$listen/status (data in $data)"
