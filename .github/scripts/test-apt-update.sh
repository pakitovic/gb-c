#!/bin/sh
# Checks apt-update.sh on a scratch directory: the sources that name
# packages.microsoft.com go, in either format, and Ubuntu's stay.
set -eu
here=$(dirname "$0")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src="$tmp/sources.list.d"
mkdir "$src"
echo 'deb [arch=amd64] https://packages.microsoft.com/ubuntu/24.04/prod noble main' \
  > "$src/microsoft-prod.list"
printf 'Types: deb\nURIs: https://packages.microsoft.com/repos/azure-cli/\n' \
  > "$src/azure-cli.sources"
printf 'Types: deb\nURIs: http://archive.ubuntu.com/ubuntu/\n' \
  > "$src/ubuntu.sources"
echo 'deb http://ppa.launchpadcontent.net/x/y/ubuntu noble main' \
  > "$src/other.list"
APT_SOURCES_DIR="$src" SUDO='' APT_GET_UPDATE="touch $tmp/updated" \
  "$here/apt-update.sh"
fail=0
for f in microsoft-prod.list azure-cli.sources; do
  if [ -e "$src/$f" ]; then echo "FAIL: $f kept"; fail=1; fi
done
for f in ubuntu.sources other.list; do
  if [ ! -e "$src/$f" ]; then echo "FAIL: $f removed"; fail=1; fi
done
if [ ! -e "$tmp/updated" ]; then echo "FAIL: no update ran"; fail=1; fi
# An empty directory is not an error.
rm -f "${src:?}"/*
APT_SOURCES_DIR="$src" SUDO='' APT_GET_UPDATE=true "$here/apt-update.sh" \
  || { echo "FAIL: empty directory"; fail=1; }
# A failed refresh fails the script.
if APT_SOURCES_DIR="$src" SUDO='' APT_GET_UPDATE=false \
  "$here/apt-update.sh"; then
  echo "FAIL: a failed apt-get update was ignored"
  fail=1
fi
[ "$fail" -eq 0 ] && echo "apt-update.sh: all checks pass"
exit "$fail"
