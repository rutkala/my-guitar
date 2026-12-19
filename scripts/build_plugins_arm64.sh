#!/usr/bin/env bash
# build_plugins_arm64.sh — build GxBlueAmp + GxUltraCab DSP for arm64-v8a
# plus the static lilv stack (zix, serd, sord, sratom, lilv) into build/lv2-prefix.
# Step 2, DSP-only: no X11/cairo plugin UIs (plan §3.1, generic sliders in v1).
#
# Target NDK: 28.2.13676358 (16 KB page alignment by default + explicit
# -Wl,-z,max-page-size=16384 flag verified by llvm-readelf).
#
# Mechanism (from GuitarRackCraft's cmake/targets/gx_plugins.cmake and
# lv2_libs.cmake):
#   - LV2 headers (header-only) + lv2.pc
#   - zix / serd / sord / sratom via Meson (--default-library=static) + NDK cross file
#   - lilv (atsushieno android branch) via waf, --static --no-utils
#   - one NDK clang++ invocation per plugin DSP .so:
#       plugin/gx_blueamp.cpp  -> gx_blueamp.so
#       plugin/gx_ultracab.cpp -> gx_ultracab.so
#   - TTLs copied from each plugin's plugin/ dir.
#
# NOTE: GxUltraCab does NOT load IR files — it is a Faust filter-based
# cab sim (2 inputs / 2 outputs, stereo mixed to mono by the host).
#
# Prereqs: ANDROID_NDK_HOME (NDK 28.2.13676358), meson, ninja,
# pkg-config, python3, git, patch. Run ./scripts/fetch_deps.sh first.
# Fails loudly on any error — never ships a partial bundle.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to NDK 28.2.13676358}"
command -v meson >/dev/null || { echo "ERROR: meson is required"; exit 1; }
command -v ninja >/dev/null || { echo "ERROR: ninja is required"; exit 1; }
command -v pkg-config >/dev/null || { echo "ERROR: pkg-config is required"; exit 1; }
command -v python3 >/dev/null || { echo "ERROR: python3 is required"; exit 1; }

EXPECTED_NDK="28.2.13676358"
NDK="$ANDROID_NDK_HOME"
if [ -f "$NDK/source.properties" ]; then
  NDK_REV=$(grep '^Pkg.Revision' "$NDK/source.properties" | cut -d= -f2- | tr -d '[:space:]' || true)
  echo "== Using NDK $NDK (Pkg.Revision=${NDK_REV:-unknown}) =="
  if [ "$NDK_REV" != "$EXPECTED_NDK" ]; then
    echo "WARNING: expected NDK $EXPECTED_NDK, got ${NDK_REV:-unknown}"
  fi
fi

API=26
PREFIX="$PWD/build/lv2-prefix"
OUT="$PWD/app/src/main/assets/plugins"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
CC="$TC/bin/aarch64-linux-android${API}-clang"
CXX="$TC/bin/aarch64-linux-android${API}-clang++"
READELF="$TC/bin/llvm-readelf"
NM="$TC/bin/llvm-nm"
for tool in "$CC" "$CXX" "$READELF" "$NM" "$TC/bin/llvm-ar" "$TC/bin/llvm-strip"; do
  [ -x "$tool" ] || { echo "ERROR: required NDK tool missing or not executable: $tool"; exit 1; }
done
export PATH="$TC/bin:$PATH"
mkdir -p "$PREFIX" "$OUT" "$PWD/build"

# --- 0. Sources must be present (fetch_deps.sh) ---
for d in GxPlugins.lv2 lv2 zix serd sord sratom lilv; do
  [ -d "third_party/$d" ] || { echo "ERROR: third_party/$d missing — run ./scripts/fetch_deps.sh"; exit 1; }
done
for sub in GxBlueAmp.lv2 GxUltraCab.lv2; do
  [ -d "third_party/GxPlugins.lv2/$sub/plugin" ] || {
    echo "ERROR: third_party/GxPlugins.lv2/$sub/plugin missing — run ./scripts/fetch_deps.sh"
    exit 1
  }
done

# --- 1. LV2 headers (header-only) + lv2.pc ---
mkdir -p "$PREFIX/include" "$PREFIX/lib/pkgconfig"
rm -rf "$PREFIX/include/lv2"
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

# --- 2. Meson cross file (NDK clang, aarch64, API 26, static + PIC + 16 KB align) ---
cat > "$PWD/build/android_cross.txt" <<EOF
[binaries]
c = '$CC'
cpp = '$CXX'
ar = '$TC/bin/llvm-ar'
strip = '$TC/bin/llvm-strip'
pkgconfig = 'pkg-config'
[built-in options]
c_args = ['-fPIC', '-DANDROID']
cpp_args = ['-fPIC', '-DANDROID']
c_link_args = ['-Wl,-z,max-page-size=16384']
cpp_link_args = ['-Wl,-z,max-page-size=16384']
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
[properties]
pkg_config_libdir = '$PREFIX/lib/pkgconfig'
EOF

export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig"
export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig"

# --prefix is essential: without it meson install writes to /usr/local.
# --default-library=static is essential: CMakeLists.txt links lib*-0.a statically.
# Each drobilla/lv2 lib exposes a slightly different subset of meson options
# (e.g. zix has no "tools"), so retry dropping any unknown option reported.
meson_setup() {
  local lib="$1"
  local opts="--cross-file $PWD/build/android_cross.txt --buildtype=release --default-library=static --prefix $PREFIX -Dtests=disabled -Dtools=disabled -Ddocs=disabled"
  local dir="$PWD/build/meson-$lib"
  for _ in 1 2 3 4 5; do
    rm -rf "$dir"
    if meson setup $opts "$dir" "third_party/$lib" 2>&1 | tee "$dir.log"; then
      return 0
    fi
    local bad
    bad=$(grep -oE 'Unknown option(s)?: "[^"]*"' "$dir.log" | head -1 | sed -E 's/Unknown options?: "([^"]*)"/\1/' || true)
    if [ -z "$bad" ]; then
      echo "ERROR: meson setup failed for $lib for another reason (see $dir.log)"
      return 1
    fi
    echo "meson: $lib has no option '$bad' — retrying without it"
    opts="${opts// -D$bad=disabled/}"
  done
  echo "ERROR: meson setup failed for $lib after retries"
  return 1
}

# Build in strict dependency order: zix, serd, sord, sratom.
for lib in zix serd sord sratom; do
  if [ ! -f "$PREFIX/lib/lib${lib}-0.a" ]; then
    echo "== meson (static): $lib =="
    meson_setup "$lib"
    meson compile -C "$PWD/build/meson-$lib"
    meson install -C "$PWD/build/meson-$lib"
  else
    echo "== lib${lib}-0.a already built, skipping =="
  fi
  test -f "$PREFIX/lib/lib${lib}-0.a" || {
    echo "ERROR: expected static archive missing: $PREFIX/lib/lib${lib}-0.a"
    ls -la "$PREFIX/lib" || true
    exit 1
  }
done

# --- 3. lilv via waf (atsushieno android branch, static, no utils) ---
if [ ! -f "$PREFIX/lib/liblilv-0.a" ]; then
  echo "== waf (static): lilv =="
  if [ -d third_party/patches/lilv ]; then
    for p in third_party/patches/lilv/*.patch; do
      [ -f "$p" ] || continue
      if (cd third_party/lilv && git apply --check "../../$p" 2>/dev/null); then
        echo "Applying lilv patch: $p"
        (cd third_party/lilv && git apply "../../$p")
      else
        echo "Skipping lilv patch (already applied or not applicable): $p"
      fi
    done
  fi
  (cd third_party/lilv && git submodule update --init --recursive)
  (cd third_party/lilv && \
    env CC="$CC" CXX="$CXX" AR="$TC/bin/llvm-ar" STRIP="$TC/bin/llvm-strip" \
      RANLIB="$TC/bin/llvm-ranlib" NM="$NM" LD="$TC/bin/ld.lld" \
      SERD_DIR="$PREFIX" SORD_DIR="$PREFIX" ZIX_DIR="$PREFIX" \
      CFLAGS="-fPIC -DANDROID -Wno-error=implicit-function-declaration" CXXFLAGS="-fPIC -DANDROID" \
      PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" \
      PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig" \
      python3 waf configure --prefix="$PREFIX" --static --no-utils && \
    env PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" \
      PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig" \
      python3 waf build && \
    env PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" \
      PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig" \
      python3 waf install)
fi
test -f "$PREFIX/lib/liblilv-0.a" || {
  echo "ERROR: liblilv-0.a was not built"
  ls -la "$PREFIX/lib" || true
  exit 1
}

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
  [ -f "$dir/plugin/$src" ] || {
    echo "ERROR: missing plugin source $dir/plugin/$src"
    ls -la "$dir/plugin" || true
    exit 1
  }
  rm -rf "$outdir"
  mkdir -p "$outdir"
  echo "== $bundle: $so =="
  "$CXX" -DANDROID -fPIC -O2 -Wall -std=c++17 -fomit-frame-pointer \
    -ffunction-sections -fdata-sections -fno-rtti -fno-exceptions \
    -I"$COMPAT" -I"$PREFIX/include" \
    -I"$dir" -I"$dir/dsp" -I"$dir/plugin" \
    -shared -static-libstdc++ \
    -Wl,--gc-sections -Wl,-z,noexecstack -Wl,-z,max-page-size=16384 -Wl,--no-undefined \
    "$dir/plugin/$src" -lm -llog -o "$outdir/$so"
  cp "$dir/plugin/manifest.ttl" "$outdir/manifest.ttl"
  cp "$dir/plugin/"*.ttl "$outdir/" 2>/dev/null || true
  # Verify manifest declares the built binary.
  grep -q "$so" "$outdir/manifest.ttl" || {
    echo "ERROR: $outdir/manifest.ttl does not reference $so"
    exit 1
  }
  # The UI .so is NOT built in v1; lilv ignores unavailable UIs on headless load.
}

build_plugin GxBlueAmp.lv2 gx_blueamp.cpp gx_blueamp.so
build_plugin GxUltraCab.lv2 gx_ultracab.cpp gx_ultracab.so

# --- 6. Verify ELF architecture, LV2 export, and 16 KB page alignment ---
verify_elf() {
  local so="$1"
  echo "== verify $so =="

  # 6a. ELF64 AArch64 check
  local hdr
  hdr=$("$READELF" -h "$so")
  echo "$hdr" | grep -q "ELF64" || { echo "ERROR: $so is not ELF64"; exit 1; }
  echo "$hdr" | grep -q "AArch64" || { echo "ERROR: $so is not AArch64 (arm64-v8a)"; exit 1; }

  # 6b. LV2 entry point export check
  "$NM" -D --defined-only "$so" | grep -q '\blv2_descriptor\b' || {
    echo "ERROR: $so has no exported lv2_descriptor symbol"
    exit 1
  }

  # 6c. 16 KB (0x4000) alignment check for every LOAD segment
  local load_count=0
  while read -r line; do
    local align_hex
    align_hex=$(echo "$line" | awk '{print $NF}')
    if [[ ! "$align_hex" =~ ^0x[0-9a-fA-F]+$ ]]; then
      echo "ERROR: unexpected LOAD alignment value '$align_hex' in $so: $line"
      exit 1
    fi
    local align_dec=$((align_hex))
    if [ "$align_dec" -lt 16384 ]; then
      echo "ERROR: $so LOAD segment is NOT 16 KB aligned ($align_hex < 0x4000): $line"
      exit 1
    fi
    load_count=$((load_count + 1))
    echo "  LOAD align=$align_hex OK"
  done < <("$READELF" -lW "$so" | awk '$1 == "LOAD"')

  if [ "$load_count" -eq 0 ]; then
    echo "ERROR: $so has no LOAD segments"
    exit 1
  fi
  echo "  ELF64 AArch64 + lv2_descriptor + 16 KB alignment ($load_count LOAD segments) OK"
}

for so in "$OUT"/GxBlueAmp.lv2/*.so "$OUT"/GxUltraCab.lv2/*.so; do
  verify_elf "$so"
done

ls -R "$OUT"
echo "OK: GxBlueAmp + GxUltraCab built and verified for arm64-v8a in $OUT"
{
  echo "# Plugin build — recorded at build time"
  echo "# Date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "GxPlugins.lv2 $(git -C third_party/GxPlugins.lv2 rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "GxBlueAmp.lv2 $(git -C third_party/GxPlugins.lv2/GxBlueAmp.lv2 rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "GxUltraCab.lv2 $(git -C third_party/GxPlugins.lv2/GxUltraCab.lv2 rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "lilv $(git -C third_party/lilv rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "NDK $NDK"
} > third_party/VERSIONS.md
