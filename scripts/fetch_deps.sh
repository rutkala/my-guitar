#!/usr/bin/env bash
# fetch_deps.sh — fetch + record native dependency sources (dev machine / CI).
# Run from the repo root of this project. Requires: git, cmake, ninja.
# This script only CLONES sources and records exact commits in
# third_party/VERSIONS.md. It does not build anything.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p third_party
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to NDK 28.2.13676358}"

echo "== LV2 headers (header-only) =="
if [ ! -d "third_party/lv2" ]; then
  git clone "https://gitlab.com/lv2/lv2.git" third_party/lv2
fi

echo "== zix / serd / sord / sratom (dependency order, as GuitarRackCraft) =="
for repo in zix serd sord; do
  if [ ! -d "third_party/$repo" ]; then
    git clone "https://gitlab.com/drobilla/$repo.git" "third_party/$repo"
  fi
done
# sratom lives under the lv2 group, NOT drobilla — cloning it from
# drobilla fails with "could not read Username for 'https://gitlab.com'".
if [ ! -d "third_party/sratom" ]; then
  git clone "https://gitlab.com/lv2/sratom.git" third_party/sratom
fi

echo "== GuitarRackCraft (GPLv3, reference + lilv patches) =="
# Clone before copying patches so patches are actually found on first run.
if [ ! -d "third_party/GuitarRackCraft" ]; then
  git clone "https://github.com/Varcain/GuitarRackCraft" third_party/GuitarRackCraft
fi

echo "== lilv (atsushieno Android fork only — upstream lilv has no Android branch) =="
if [ ! -d "third_party/lilv" ]; then
  git clone --branch android --recurse-submodules "https://github.com/atsushieno/lilv" third_party/lilv
else
  git -C third_party/lilv submodule update --init --recursive
fi

echo "== lilv patches (GuitarRackCraft 3rd_party/patches/lilv, if present) =="
if [ -d "third_party/GuitarRackCraft/3rd_party/patches/lilv" ]; then
  mkdir -p third_party/patches/lilv
  cp third_party/GuitarRackCraft/3rd_party/patches/lilv/*.patch third_party/patches/lilv/ 2>/dev/null || true
  ls -la third_party/patches/lilv
else
  echo "NOTE: no GuitarRackCraft lilv patches directory found."
fi

echo "== GxPlugins.lv2 (GPL-3.0, clone without recursive submodules, init only GxBlueAmp + GxUltraCab) =="
if [ ! -d "third_party/GxPlugins.lv2" ]; then
  git clone "https://github.com/brummer10/GxPlugins.lv2" third_party/GxPlugins.lv2
fi
git -C third_party/GxPlugins.lv2 submodule update --init GxBlueAmp.lv2 GxUltraCab.lv2

# Fail loudly if either required plugin submodule is missing.
for sub in GxBlueAmp.lv2 GxUltraCab.lv2; do
  if [ ! -d "third_party/GxPlugins.lv2/$sub/plugin" ]; then
    echo "ERROR: submodule third_party/GxPlugins.lv2/$sub/plugin missing after init"
    exit 1
  fi
done

{
  echo "# Vendored dependency versions — recorded at fetch time"
  echo "# Date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  for d in third_party/*/; do
    [ -d "$d/.git" ] && echo "$d $(git -C "$d" rev-parse HEAD) $(git -C "$d" describe --tags 2>/dev/null || true)"
  done
  for sub in GxBlueAmp.lv2 GxUltraCab.lv2; do
    echo "third_party/GxPlugins.lv2/$sub $(git -C "third_party/GxPlugins.lv2/$sub" rev-parse HEAD 2>/dev/null || echo unknown)"
  done
} > third_party/VERSIONS.md
cat third_party/VERSIONS.md
echo "Done. Next: ./scripts/build_plugins_arm64.sh"
