# Step 2 Build Report — my-guitar Native Android Sound Engine

**Date:** 2026-12-20
**Repo / directory:** `rutkala/my-guitar` (`native/my-guitar-android/`)
**Pushed to GitHub:** No (per instruction)

## Why `./gradlew :app:assembleDebug -PwithLilv=true` was NOT run here

This environment has no JDK, no Android SDK, no Android NDK (`28.2.13676358`), no Gradle binary, and no `gradlew` wrapper script in the repo (checked `which java javac gradle adb` and `/opt`, `/usr/lib/jvm`, env vars). No APK or arm64 `.so` build is claimed here.

## Changes implemented

### 1. Lock-free, allocation-free Oboe audio callback
- [audio_engine.h](app/src/main/cpp/audio_engine.h) / [audio_engine.cpp](app/src/main/cpp/audio_engine.cpp): Kept the existing Oboe stream opening flow (Output, LowLatency, Exclusive then Shared fallback, real device sample rate, 2-burst buffer, `calculateLatencyMillis()`, `getXRunCount()`, error callbacks).
  - Replaced `std::mutex pendingMutex_` + `std::vector<PendingPluck>` with a fixed-size lock-free SPSC ring buffer (`std::array<PendingPluck, 64>` with acquire/release atomics).
  - Made `running_`, `xruns_`, `latencyFrames_`, and `sampleRate_` `std::atomic`.
  - Updated `onAudioReady()` and `onErrorBeforeClose()` to use the `oboe::AudioStream* stream` callback parameter instead of reading `std::shared_ptr<oboe::AudioStream> stream_` on the real-time thread.
  - Added `loadPlugins(const std::string& pluginDir)` (off the audio thread) and reloads plugins at the real stream sample rate in `start()` if it differs from the load rate.
  - Guarded `error_` with `errorMutex_` (never locked on the audio thread).
- [karplus_strong.h](app/src/main/cpp/karplus_strong.h) / [karplus_strong.cpp](app/src/main/cpp/karplus_strong.cpp): Pre-allocated the ring buffer once in `init(sampleRate)` down to `20 Hz`; added non-allocating `setFrequency()` so `StringBank::pluck()` on the audio thread never allocates. Capped pluck velocity at `0.2f` (`kMaxPluckVelocity`).

### 2. Gain staging, immediate-attack limiter, and missing-plugin fallback
- [plugin_chain.h](app/src/main/cpp/plugin_chain.h) / [plugin_chain.cpp](app/src/main/cpp/plugin_chain.cpp):
  - Enforced gain staging (linear constants, no makeup gain): pluck cap `0.2` (in `PluckedString`/`AudioEngine`), `-12 dB` (`0.25118864f`) before amp, `-6 dB` (`0.50118723f`) after amp, `-6 dB` (`0.50118723f`) after cab.
  - Replaced the `tanh` placeholder limiter with an immediate-attack gain limiter at `-1 dBFS` (`0.89125094f`), 50 ms exponential release, no makeup gain, NaN-safe (zeroes non-finite samples).
  - Disabled the placeholder electric fallback when a plugin is missing: electric mode passes dry audio through for missing slots and reports `"missing: GxBlueAmp, GxUltraCab (passing dry audio)"` (plus `lastError()`) in `status()`.
  - Made `mode_`, `cabBypassed_`, `amp_`, `cab_` atomic for lock-free UI/audio thread handoff.
  - Did **not** use the old placeholder RMS `0.90` / peak `1.00` figures to tune gains. Real plugin stage RMS/peak must be measured once the arm64 plugins run.

### 3. LV2 / Lilv host fixes and plugin loading
- [lv2_host.h](app/src/main/cpp/lv2_host.h) / [lv2_host.cpp](app/src/main/cpp/lv2_host.cpp):
  - Added exact URIs:
    - `kGxBlueAmpUri = "http://guitarix.sourceforge.net/plugins/gx_blueamp_#_blueamp_"`
    - `kGxUltraCabUri = "http://guitarix.sourceforge.net/plugins/gx_ultracab_#_ultracab_"`
  - Added `hasParam()` and `setLv2PluginDirs()`.
  - Fixed linkage bug: moved `createLilvHost()` declaration out of the anonymous namespace into `namespace myguitar`.
- [lv2_host_lilv.cpp](app/src/main/cpp/lv2_host_lilv.cpp):
  - Replaced non-existent `lilv_world_add_bundle_path()` with directory scan (`opendir`/`readdir`) + `lilv_new_file_uri()` (trailing `/`) + `lilv_world_load_bundle()`, plus `lilv_world_load_specifications()` and `lilv_world_load_plugin_classes()`.
  - Fixed `LILV_FOREACH(plugins, it, plugins)` + `lilv_plugins_get(plugins, it)`.
  - Fixed node ownership bugs: stopped freeing borrowed `const LilvNode*` from `lilv_plugin_get_uri()` and `lilv_port_get_symbol()`, and now properly frees owned `LilvNode*` from `lilv_plugin_get_name()`.
  - Fixed stereo aliasing in `LilvPluginImpl::process()`: separate pre-allocated `inScratch_` and `outScratch_` buffers (8192 floats each, zero alloc). Feeds mono to all audio inputs (both left and right for GxUltraCab) and averages stereo outputs (`0.5f * (out0 + out1)`) back to mono.
  - Connects control ports once off the audio thread. Leaves controls at TTL defaults; `AudioEngine::instantiatePluginsForRate()` forces `BYPASS = 0.0f` on both GxBlueAmp and GxUltraCab.
- [jni_bridge.cpp](app/src/main/cpp/jni_bridge.cpp): Added `Java_com_myguitar_app_AudioEngine_nativeLoadPlugins`.

### 4. Kotlin startup, asset copy, and preset URIs
- [AudioEngine.kt](app/src/main/java/com/myguitar/app/AudioEngine.kt): Added `nativeLoadPlugins` / `loadPlugins`; updated default pluck velocity to `0.2f`.
- [MainActivity.kt](app/src/main/java/com/myguitar/app/MainActivity.kt): Copies `assets/plugins/` recursively to `filesDir/plugins` (skipping `README.md`, refreshing when APK `lastUpdateTime` is newer) and calls `engine.loadPlugins(pluginsDir.absolutePath)` before `engine.start()`. Removed the outdated "built-in amp + cab" label.
- [SoundChain.kt](app/src/main/java/com/myguitar/app/SoundChain.kt): Fixed GxBlueAmp and GxUltraCab URIs to match upstream `manifest.ttl` and set `irFile = null` (GxUltraCab is a Faust filter cab sim, no IR).

### 5. Gradle and GitHub Actions
- [app/build.gradle.kts](app/build.gradle.kts): Made `MYGUITAR_WITH_LILV=ON` conditional on **both** `-PwithLilv=true` **and** `build/lv2-prefix` containing `lib/liblilv-0.a`. Warns and falls back to `OFF` if `-PwithLilv=true` is requested without `build/lv2-prefix`.
- [.github/workflows/android.yml](.github/workflows/android.yml): Made `build-debug-apk` depend on `build-plugins` (`needs: build-plugins`), uploaded/downloaded both `gxplugins-arm64` (`app/src/main/assets/plugins/`) and `lv2-prefix-arm64` (`build/lv2-prefix/`), verified the static archives and plugin `.so` files exist, and changed the build command to `gradle :app:assembleDebug -PwithLilv=true --stacktrace --info`.

### 6. Build scripts
- [scripts/fetch_deps.sh](scripts/fetch_deps.sh):
  - Clones `GuitarRackCraft` **before** copying its `lilv` patches (fixes ordering bug).
  - Clones `GxPlugins.lv2` **without** `--recurse-submodules`, then initializes **only** `GxBlueAmp.lv2` and `GxUltraCab.lv2`.
  - Records both submodule commits in `third_party/VERSIONS.md` and fails loudly if either plugin dir is missing.
- [scripts/build_plugins_arm64.sh](scripts/build_plugins_arm64.sh):
  - Checks NDK `28.2.13676358` (`Pkg.Revision`), verifies required LLVM tools exist.
  - Configures Meson cross file with `--default-library=static`, `-fPIC`, `-DANDROID`, and `-Wl,-z,max-page-size=16384`; builds in dependency order `zix serd sord sratom` and asserts each `lib*-0.a` exists.
  - Fixed `grep` under `set -euo pipefail` in `meson_setup` option stripping (`|| true`).
  - Builds `gx_blueamp.so` and `gx_ultracab.so` with `-static-libstdc++ -Wl,-z,noexecstack -Wl,-z,max-page-size=16384 -Wl,--no-undefined` and verifies `manifest.ttl` references the `.so`.
  - Added `verify_elf()` using `llvm-readelf` and `llvm-nm` to verify: `ELF64`, `AArch64`, exported `lv2_descriptor`, and **every `LOAD` segment alignment >= `0x4000` (16 KB)**.

## Verified locally (Linux x86_64, g++ 13)

- `bash -n scripts/fetch_deps.sh scripts/build_plugins_arm64.sh scripts/build.sh` → **PASS**
- Python YAML parse of `.github/workflows/android.yml` (`build-debug-apk` `needs: build-plugins`) → **PASS**
- Custom Step 2 unit test (`-std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined`) → **16/16 PASS**:
  - Zero heap allocations during `pluck()` + `render()`.
  - Single dry pluck peak = `0.19977` (capped at `<= 0.2`).
  - SPSC queue overflow (>64 pending plucks) handled safely.
  - Missing plugins pass exact dry audio and report `missing: GxBlueAmp, GxUltraCab (passing dry audio)`.
  - Exact `-12 dB` pre-amp, `-6 dB` post-amp, `-6 dB` post-cab, cab bypass, and immediate-attack `-1 dBFS` gain limiter (zero overshoot, linear below threshold, no makeup gain, NaN-safe).
- Compile + symbol linkage check of `lv2_host_lilv.cpp` and `lv2_host.cpp` with `-DMYGUITAR_WITH_LILV -Wall -Wextra -Werror` against a mock `lilv/lilv.h` matching upstream signatures → **PASS** (`createLilvHost` and `setLv2PluginDirs` match).
- Sibling `../host-test` rebuilt cleanly (`0` warnings). Its 3 legacy placeholder assertions failed as expected because placeholder electric fallback is now disabled and dry pluck is capped at `0.2`:
  - `dry`: rms=`0.0283`, peak=`0.1998`
  - `electric` (no plugins → dry passthrough): rms=`0.0283`, peak=`0.1998`
  - `strum` (6 strings): rms=`0.0585`, peak=`0.8913` (`-1 dBFS` limiter ceiling)
- 16 KB `LOAD` alignment parser tested against `0x1000` (fail), `0x4000` (pass), `0x10000` (pass) → **PASS**.

## NOT verified here / risks to check next

1. **Full CI / NDK build** (`fetch_deps.sh`, `build_plugins_arm64.sh`, `gradle :app:assembleDebug -PwithLilv=true`) has NOT been run yet — run it on GitHub Actions or a dev machine with JDK 17 + SDK 35 + NDK `28.2.13676358`.
2. **Android 10+ / `targetSdk 35` SELinux W^X risk for `dlopen()` from `filesDir/plugins`:** Assets are copied to `filesDir/plugins` so Lilv can scan them as requested. On some Android 10–15 devices with `targetSdk 35`, `dlopen()` on `.so` files in writable `app_data_file` (`filesDir`) can be denied by SELinux (`avc: denied { execute }`). If `lilv_plugin_instantiate()` fails on the phone with a `dlopen` permission error, the production fix is to package `gx_blueamp.so` and `gx_ultracab.so` in `app/src/main/jniLibs/arm64-v8a/` (read-only executable `nativeLibraryDir`) and point the copied TTL `lv2:binary` paths in `filesDir/plugins/` at `applicationInfo.nativeLibraryDir`.
3. **Real plugin stage measurements:** Measure actual RMS and peak at dry, pre-amp, post-amp, post-cab, and post-limiter stages with real `GxBlueAmp` and `GxUltraCab` running on arm64 (phone or emulator), and adjust gain staging only from those measured numbers.
4. **Upstream `GxPlugins` compile verification:** `gx_blueamp.cpp` / `gx_ultracab.cpp` could not be cloned or compiled here; verify `-static-libstdc++` and `-Wl,--no-undefined` succeed in the `build-plugins` CI job.
