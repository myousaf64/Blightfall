#!/usr/bin/env bash
# Compares the SHA-256 of each rendered PNG with tests/golden.sha256.
# Usage: golden.sh [--update] <blightgen binary>
set -euo pipefail
export LC_ALL=C

update=0
if [ "${1:-}" = --update ]; then
  update=1
  shift
fi
if [ $# -ne 1 ]; then
  echo "usage: golden.sh [--update] <blightgen binary>" >&2
  exit 2
fi

tests=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
golden="$tests/golden.sha256"
build=$(cd "$(dirname "$1")" && pwd)
binary="$build/$(basename "$1")"

# A new folder, so an old PNG cannot hide a missing one.
work=$(mktemp -d "$build/golden.XXXXXX")
cd "$work"
for recipe in "$tests"/../recipes/*.json; do
  for seed in 42 7; do
    "$binary" "$recipe" "$seed" 128 > /dev/null
  done
done
sha256sum out/*.png > actual.sha256

if [ "$update" -eq 1 ]; then
  cp actual.sha256 "$golden"
else
  status=0
  # Finds a changed hash, and a hash without a PNG.
  sha256sum --check --strict --quiet "$golden" || status=1
  # Finds a PNG without a hash.
  while read -r _ png; do
    if ! grep -qF "  $png" "$golden"; then
      echo "$png: no hash in tests/golden.sha256"
      status=1
    fi
  done < actual.sha256
  if [ "$status" -ne 0 ]; then
    echo "The PNG files are in $work. See 'Golden hashes' in docs/CONTRIBUTING.md."
    exit 1
  fi
fi

rm out/*.png actual.sha256
rmdir out "$work"
