#!/usr/bin/env bash
# fetch_deps.sh — fetch + record native dependency sources (dev machine).
# Run from the repo root of this project. Requires: git, cmake, ninja.
# This script only CLONES sources and records exact commits in
# third_party/VERSIONS.md. It does not build anything.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p third_party
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the NDK 28+ directory}"

echo "== lilv / serd / sord (atsushieno Android forks) =="
for repo in lilv serd sord; do
  if [ ! -d "third_party/$repo" ]; then
    git clone --branch android "https://github.com/atsushieno/$repo" "third_party/$repo"
  fi
done

echo "== GxPlugins.lv2 (GPL-3.0, first set only) =="
if [ ! -d "third_party/GxPlugins.lv2" ]; then
  git clone --recurse-submodules "https://github.com/brummer10/GxPlugins.lv2" third_party/GxPlugins.lv2
fi

echo "== GuitarRackCraft (GPLv3, reference only — study, do not copy blindly) =="
if [ ! -d "third_party/GuitarRackCraft" ]; then
  git clone "https://github.com/Varcain/GuitarRackCraft" third_party/GuitarRackCraft
fi

{
  echo "# Vendored dependency versions — recorded at fetch time"
  echo "# Date: $(date -u +%Y-%m-%d)"
  for d in third_party/*/; do
    [ -d "$d/.git" ] && echo "$d $(git -C "$d" rev-parse HEAD) $(git -C "$d" describe --tags 2>/dev/null || true)"
  done
} > third_party/VERSIONS.md
cat third_party/VERSIONS.md
echo "Done. Next: ./scripts/build_plugins_arm64.sh"
