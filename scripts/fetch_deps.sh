#!/usr/bin/env bash
# fetch_deps.sh — fetch + record native dependency sources (dev machine).
# Run from the repo root of this project. Requires: git, cmake, ninja.
# This script only CLONES sources and records exact commits in
# third_party/VERSIONS.md. It does not build anything.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p third_party
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the NDK 28+ directory}"

echo "== LV2 headers (header-only) =="
if [ ! -d "third_party/lv2" ]; then
  git clone "https://gitlab.com/lv2/lv2.git" third_party/lv2
fi

echo "== serd / zix / sord / sratom (upstream drobilla, as GuitarRackCraft) =="
for repo in serd zix sord; do
  if [ ! -d "third_party/$repo" ]; then
    git clone "https://gitlab.com/drobilla/$repo.git" "third_party/$repo"
  fi
done
# sratom lives under the lv2 group, NOT drobilla — cloning it from
# drobilla fails with "could not read Username for 'https://gitlab.com'".
if [ ! -d "third_party/sratom" ]; then
  git clone "https://gitlab.com/lv2/sratom.git" third_party/sratom
fi

echo "== lilv (atsushieno Android fork only — upstream lilv has no Android branch) =="
if [ ! -d "third_party/lilv" ]; then
  git clone --branch android --recurse-submodules "https://github.com/atsushieno/lilv" third_party/lilv
fi

echo "== lilv patches (GuitarRackCraft 3rd_party/patches/lilv, if present) =="
if [ -d "third_party/GuitarRackCraft/3rd_party/patches/lilv" ]; then
  mkdir -p third_party/patches/lilv
  cp third_party/GuitarRackCraft/3rd_party/patches/lilv/*.patch third_party/patches/lilv/ 2>/dev/null || true
fi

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
