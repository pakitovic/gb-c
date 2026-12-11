#!/bin/sh
# Refreshes apt's package index on a GitHub-hosted Ubuntu runner without
# the image's Microsoft sources. The image lists packages.microsoft.com
# (.NET, PowerShell, the Azure CLI), which CI installs nothing from, and
# a refusal there fails `apt-get update` as a whole: on 2026-12-11 it
# answered 403 and cut two jobs within fifteen minutes (runs 48825549758
# and 48828911737). Every package CI installs comes from Ubuntu's own
# archive, so the Microsoft entries are removed first.
#
# test-apt-update.sh runs it on a scratch directory: APT_SOURCES_DIR names
# the directory, SUDO the command that removes (empty: none) and
# APT_GET_UPDATE the refresh to run afterwards.
set -eu
dir=${APT_SOURCES_DIR:-/etc/apt/sources.list.d}
sudo=${SUDO-sudo}
removed=0
for f in "$dir"/*.list "$dir"/*.sources; do
  [ -f "$f" ] || continue
  if grep -q 'packages\.microsoft\.com' "$f"; then
    echo "Removing $f (packages.microsoft.com)"
    $sudo rm -f "$f"
    removed=1
  fi
done
if [ "$removed" -eq 0 ]; then
  echo "No source in $dir names packages.microsoft.com"
fi
${APT_GET_UPDATE:-sudo apt-get update}
