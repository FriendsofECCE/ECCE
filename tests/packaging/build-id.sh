#!/bin/bash
# build-id.sh <installed tree>...: fail unless each tree's
# data/client/config/BuildId holds a full commit id.  "unknown" means git
# could not read the checkout at build time, and tests/apps then cannot tell
# this install from a stale one (#1317).
set -u
bad=0
for root in "$@"; do
  f=$root/data/client/config/BuildId
  if [ ! -f "$f" ]; then
    echo "$root: no data/client/config/BuildId"; bad=1; continue
  fi
  id=$(tr -d '\r\n' < "$f")
  if printf '%s' "$id" | grep -Eqx '[0-9a-f]{40}'; then
    echo "$root: BuildId $id"
  else
    echo "$root: BuildId is '$id', not a commit"; bad=1
  fi
done
exit $bad
