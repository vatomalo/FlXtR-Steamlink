#!/usr/bin/env bash
# Run a build command; retry it (at most 3 attempts in all, 60 s then 180 s
# apart) ONLY when its output shows a transient dependency-download failure
# such as Maven Central's HTTP 429 rate limit. Any other failure is returned
# at once. Dependency versions are never changed.
#
#   scripts/retry-on-network-error.sh COMMAND [ARG...]
set -uo pipefail
pattern='Received status code (429|5[0-9][0-9])|Too Many Requests|Could not GET .*(timed out|Connection reset)|Read timed out|Connection timed out|Remote host terminated the handshake'
log=$(mktemp)
trap 'rm -f -- "$log"' EXIT
delays=(60 180)
for attempt in 1 2 3; do
    "$@" 2>&1 | tee "$log"
    status=${PIPESTATUS[0]}
    ((status == 0)) && exit 0
    if ((attempt == 3)) || ! grep -Eq "$pattern" "$log"; then exit "$status"; fi
    wait=${delays[$((attempt - 1))]}
    echo "::warning::Dependency download failed (rate limit or network). Retry $attempt of 2 in ${wait}s."
    sleep "$wait"
done
