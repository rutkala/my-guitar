#!/usr/bin/env bash
# build_plugins_arm64.sh — build GxPlugins for arm64-v8a (dev machine).
# Prereq: ./scripts/fetch_deps.sh, ANDROID_NDK_HOME set (NDK 28+),
# and the GxPlugins build deps for the host (see upstream README).
# This is the step that turns the plan into real .lv2 bundles.
# It is NOT run in this VM (no NDK here) and its output is NOT in this
# delivery — run it on a dev machine and check the bundles load.
#
# Step 2 needs ONLY: GxBlueAmp + GxUltraCab.
# Step 3 adds: GxSD1 + GxPlexi (+ GxMicroAmp).
# Do NOT build the whole ~40-plugin repo in v1.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the NDK 28+ directory}"
GX=third_party/GxPlugins.lv2
OUT=app/src/main/assets/plugins
mkdir -p "$OUT"

# GxPlugins build with the NDK toolchain (upstream uses make; the exact
# cross-compile flags are in GuitarRackCraft's 3rd_party build scripts —
# adapt them here and record what you used in third_party/VERSIONS.md).
# Expected result per plugin, e.g.:
#   $OUT/GxBlueAmp.lv2/{GxBlueAmp.so, manifest.ttl, GxBlueAmp.ttl}
#   $OUT/GxUltraCab.lv2/{GxUltraCab.so, manifest.ttl, GxUltraCab.ttl}
#
# After building, verify on the host before shipping:
#   1. file $OUT/*/*.so  -> ARM aarch64, not x86_64
#   2. ${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/*/bin/llvm-readelf \
#        -l $OUT/*/*.so | grep -i "16K\|LOAD"  # 16 KB page alignment
#   3. lilv scan of $OUT lists GxBlueAmp + GxUltraCab (see lv2_host).
#
# TODO (dev machine): fill in the exact make invocation once it is
# proven against the pinned GxPlugins commit. Do not guess flags here.
echo "TODO: implement the NDK cross-build for GxBlueAmp + GxUltraCab"
echo "against the pinned commit in third_party/VERSIONS.md, then verify"
echo "with the three checks above. See GuitarRackCraft 3rd_party/README.md."
exit 1
