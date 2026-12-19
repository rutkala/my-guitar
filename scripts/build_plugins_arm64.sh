#!/usr/bin/env bash
# build_plugins_arm64.sh — build GxBlueAmp + GxUltraCab DSP for arm64-v8a.
# Step 2, DSP-only: no X11/cairo plugin UIs (plan §3.1, generic sliders in v1).
#
# Mechanism (from GuitarRackCraft's cmake/targets/gx_plugins.cmake and
# lv2_libs.cmake, inspected 2026-12-19 — see sound-vst-plan.md):
#   - LV2 headers (header-only) + lv2.pc
#   - serd / zix / sord / sratom via Meson + NDK cross file
#   - lilv (atsushieno android branch) via waf, --static --no-utils
#   - one NDK clang++ invocation per plugin DSP .so:
#       plugin/gx_blueamp.cpp  -> gx_blueamp.so   (NOT GxBlueAmp.so —
#       upstream Makefile NAME is gx_blueamp and manifest.ttl declares
#       lv2:binary <gx_blueamp.so>; same for gx_ultracab.so)
#   - TTLs copied from each plugin's plugin/ dir.
#
# CORRECTION 2026-12-19: GxUltraCab does NOT load IR files — it is a
# Faust filter-based cab sim (dsp/unicab_p*_table.h), no atom:Path, no
# WAV loading. Step 2 is therefore "GxBlueAmp + GxUltraCab", no IR.
# A real IR needs a convolution loader (e.g. brummer10 ImpulseLoader),
# which is a later step, not Step 2.
#
# Prereqs: ANDROID_NDK_HOME (NDK 28+), cmake >= 3.26, ninja, meson,
# pkg-config, python3, git, patch. Run ./scripts/fetch_deps.sh first.
# This script is NOT run in this VM (no NDK here). In CI it runs in the
# build-plugins job (.github/workflows/android.yml). It fails loudly on
# any error — do not ship a partial bundle.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the NDK 28+ directory}"
command -v meson >/dev/null || { echo "ERROR: meson is required"; exit 1; }
command -v ninja >/dev/null || { echo "ERROR: ninja is required"; exit 1; }

NDK="$ANDROID_NDK_HOME"
API=26
PREFIX="$PWD/build/lv2-prefix"
OUT="$PWD/app/src/main/assets/plugins"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
CC="$TC/bin/aarch64-linux-android${API}-clang"
CXX="$TC/bin/aarch64-linux-android${API}-clang++"
export PATH="$TC/bin:$PATH"
mkdir -p "$PREFIX" "$OUT"

# --- 0. Sources must be present (fetch_deps.sh) ---
for d in GxPlugins.lv2 lv2 serd zix sord sratom lilv; do
  [ -d "third_party/$d" ] || { echo "ERROR: third_party/$d missing — run ./scripts/fetch_deps.sh"; exit 1; }
done

# --- 1. LV2 headers (header-only) + lv2.pc ---
mkdir -p "$PREFIX/include" "$PREFIX/lib/pkgconfig"
cp -r third_party/lv2/include/lv2 "$PREFIX/include/"
cat > "$PREFIX/lib/pkgconfig/lv2.pc" <<EOF
prefix=$PREFIX
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include
Name: LV2
Description: LV2 audio plugin standard
Version: 1.18.4
Libs:
Cflags: -I\${includedir}
EOF

# --- 2. Meson cross file (NDK clang, aarch64, API 26) ---
cat > "$PWD/build/android_cross.txt" <<EOF
[binaries]
c = '$CC'
cpp = '$CXX'
ar = '$TC/bin/llvm-ar'
strip = '$TC/bin/llvm-strip'
pkgconfig = 'pkg-config'
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
[properties]
pkg_config_libdir = '$PREFIX/lib/pkgconfig'
EOF

export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig"
# --prefix is essential: without it meson install writes to /usr/local
# (CI run 9: Permission denied on /usr/local/lib/libserd-0.so).
# NOTE: no -Dbenchmarks — serd has no such option (CI run 8, meson 1.10).
# Each lib has a different set of meson options (zix has no "tools" —
# CI run 10). meson_setup retries, dropping the option meson rejects,
# instead of guessing each lib's options.
meson_setup() {
  local lib="$1" opts="--cross-file $PWD/build/android_cross.txt --buildtype=release --prefix $PREFIX -Dtests=disabled -Dtools=disabled -Ddocs=disabled"
  local dir="$PWD/build/meson-$lib"
  for _ in 1 2 3 4 5; do
    rm -rf "$dir"
    if meson setup $opts "$dir" "third_party/$lib" 2>&1 | tee "$dir.log"; then
      return 0
    fi
    local bad
    bad=$(grep -o 'Unknown option: "[^"]*"' "$dir.log" | head -1 | sed 's/Unknown option: "//; s/"//')
    if [ -z "$bad" ]; then
      echo "ERROR: meson setup failed for $lib for another reason (see log above)"
      return 1
    fi
    echo "meson: $lib has no option '$bad' — retrying without it"
    opts="${opts// -D$bad=disabled/}"
  done
  echo "ERROR: meson setup failed for $lib after retries"
  return 1
}
# serd + zix first, then sord, then sratom (dependency order).
for lib in serd zix sord sratom; do
  if [ ! -f "$PREFIX/lib/lib${lib}-0.a" ] && [ ! -f "$PREFIX/lib/pkgconfig/${lib}-0.pc" ]; then
    echo "== meson: $lib =="
    meson_setup "$lib"
    meson compile -C "$PWD/build/meson-$lib"
    meson install -C "$PWD/build/meson-$lib"
  else
    echo "== $lib already built, skipping =="
  fi
done

# --- 3. lilv via waf (atsushieno android branch, static, no utils) ---
if [ ! -f "$PREFIX/lib/liblilv-0.a" ]; then
  echo "== waf: lilv =="
  # GuitarRackCraft applies two patches from 3rd_party/patches/lilv/
  # (waflib NDK compiler detection; Android dlopen fallback). Apply them
  # if vendored; if they are absent the build may fail — that failure is
  # reported, not hidden.
  if [ -d third_party/patches/lilv ]; then
    (cd third_party/lilv && git apply ../patches/lilv/*.patch 2>/dev/null || true)
  fi
  # lilv's waflib is a git submodule — waf fails with
  # "Failed to import waf ... Are submodules up to date?" without it
  # (CI run 12). fetch_deps.sh clones recursively; update here too in
  # case the checkout predates that.
  (cd third_party/lilv && git submodule update --init --recursive)
  (cd third_party/lilv && \
    env CC="$CC" CXX="$CXX" AR="$TC/bin/llvm-ar" STRIP="$TC/bin/llvm-strip" \
      RANLIB="$TC/bin/llvm-ranlib" NM="$TC/bin/llvm-nm" LD="$TC/bin/ld.lld" \
      SERD_DIR="$PREFIX" SORD_DIR="$PREFIX" ZIX_DIR="$PREFIX" \
      CFLAGS="-fPIC -DANDROID" CXXFLAGS="-fPIC -DANDROID" \
      PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" \
      python3 waf configure --prefix="$PREFIX" --static --no-utils && \
    env PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" python3 waf build && \
    env PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" python3 waf install)
fi
test -f "$PREFIX/lib/liblilv-0.a" || { echo "ERROR: liblilv-0.a was not built"; exit 1; }

# --- 4. LV2 compat redirect: bare <lv2.h> -> lv2/core/lv2.h ---
COMPAT="$PWD/build/lv2-compat"
mkdir -p "$COMPAT/lv2"
cat > "$COMPAT/lv2.h" <<'EOF'
#pragma once
#include <lv2/core/lv2.h>
EOF

# --- 5. The two DSP .so files, one NDK clang++ invocation each ---
build_plugin() {
  local bundle="$1" src="$2" so="$3"
  local dir="third_party/GxPlugins.lv2/$bundle"
  local outdir="$OUT/$bundle"
  mkdir -p "$outdir"
  echo "== $bundle: $so =="
  "$CXX" -DANDROID -fPIC -O2 -Wall -std=c++17 -fomit-frame-pointer \
    -ffunction-sections -fdata-sections -fno-rtti -fno-exceptions \
    -I"$COMPAT" -I"$PREFIX/include" \
    -I"$dir" -I"$dir/dsp" -I"$dir/plugin" \
    -shared -Wl,--gc-sections -Wl,-z,noexecstack -lm -llog \
    "$dir/plugin/$src" -o "$outdir/$so"
  cp "$dir/plugin/manifest.ttl" "$outdir/manifest.ttl"
  cp "$dir/plugin/"*.ttl "$outdir/" 2>/dev/null || true
  # The UI .so is NOT built in v1; the TTL declares it, lilv just
  # won't offer that UI. Do not fail the scan over a missing UI.
}

build_plugin GxBlueAmp.lv2 gx_blueamp.cpp gx_blueamp.so
build_plugin GxUltraCab.lv2 gx_ultracab.cpp gx_ultracab.so

# --- 6. Verify before shipping (fail loudly) ---
for so in "$OUT"/*/*.so; do
  echo "== verify $so =="
  file "$so" | grep -qi "ARM aarch64" || { echo "ERROR: $so is not ARM aarch64"; exit 1; }
  "$TC/bin/llvm-nm" -D "$so" | grep -q lv2_descriptor || { echo "ERROR: $so has no lv2_descriptor export"; exit 1; }
  "$TC/bin/llvm-readelf" -l "$so" | grep -q LOAD || { echo "ERROR: $so has no LOAD segments"; exit 1; }
done
ls -R "$OUT"
echo "OK: GxBlueAmp + GxUltraCab built for arm64-v8a in $OUT"
{
  echo "# Plugin build — recorded at build time"
  echo "# Date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "GxPlugins.lv2 $(git -C third_party/GxPlugins.lv2 rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "lilv $(git -C third_party/lilv rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "NDK $NDK"
} > third_party/VERSIONS.md
