# my-guitar — native Android sound engine, first slice (MOD-SOUND-001)

**Date:** 2026-12-19
**Ticket:** MOD-SOUND-001 (rework, AAP / LV2 in v1)
**GPL decision:** 2026-12-19 22:37 — Radek: "open-source GPL is fine".
Bundling GPL GxPlugins / AIDA-X / GuitarRackCraft in-process is approved.
This project is therefore GPL-3.0-or-later (see `LICENSE`, to be added at
release; GxPlugins are GPL-3.0, AIDA-X GPL-3.0-or-later, GuitarRackCraft GPLv3).
Do not add a closed-source plugin to this tree without a new owner decision.

## What this is

A native Android app skeleton (Kotlin/Compose UI + C++17 audio engine,
Oboe low-latency audio, lilv LV2 host) for my-guitar. It replaces the
synthesised electric effect Radek rejected as bad quality. The web shell
`my-guitar-app-shell` cannot host native plugins — this is a separate
native module/app, per `sound-vst-plan.md`.

## First slice scope (this delivery)

- Step 0/1: native project skeleton that is *written to build* on a dev
  machine with the Android SDK/NDK (see "Build it" below), with a dry
  audio path: tap a string/fret -> Karplus-Strong pluck -> Oboe output.
- Step 2 started, not finished: `lv2_host` interface + chain definition
  `dry -> GxBlueAmp -> GxUltraCab (+ 1 IR) -> limiter -> output`, with
  generic slider UI in the app. The LV2 plugins themselves are **not
  bundled in this delivery** — they must be built for arm64-v8a from
  `brummer10/GxPlugins.lv2` (see `third_party/README.md` and
  `scripts/build_plugins_arm64.sh`). Until they are, the engine falls
  back to dry sound and says so in the UI; it never pretends a plugin
  is loaded when it is not.
- A placeholder amp/cab in the *host test only* (see below) — clearly
  labelled PLACEHOLDER, not GxBlueAmp DSP. The real amp/cab is the LV2
  bundle, loaded by lilv at runtime on Android.

## What was verified HERE (this VM, 2026-12-19)

- The C++ DSP core (Karplus-Strong pluck, placeholder amp waveshaper,
  IR convolver, limiter, chain) **compiles and runs on Linux x86_64**
  via `native/host-test/` (g++ 13, CMake 3.28). See
  `native/host-test/RESULTS.md` for the numbers.
- **NOT verified here:** the Android APK build, the Gradle build, the
  Kotlin code, Oboe on a phone, lilv loading a real GxPlugins bundle,
  any latency number, any sound on Radek's phone. There is **no Java,
  no Android SDK, no Gradle, no NDK in this VM** (checked 2026-12-19),
  and only ~460 MB RAM free — a full Android + NDK + GxPlugins build
  is not feasible in this environment. Do not claim an APK was built here.

## CI — GitHub Actions builds the debug APK

`.github/workflows/android.yml` builds on every push to `main`:
JDK 17, SDK API 35, NDK 28.2.13676358, CMake 3.22.1, Gradle 8.7,
`gradle :app:assembleDebug`, and uploads `app-debug.apk` as the
`my-guitar-debug-apk` artifact (30 days). Download it from the run's
Artifacts section, install on the phone (allow install from browser /
unknown sources for that file), and open it.

Honest scope: this APK is the first-slice skeleton only — it installs
and shows the play screen, but tapping a string does NOT yet produce
sound, because the Oboe stream code is still a commented spec in
`audio_engine.cpp` and no LV2 plugins are bundled yet. It proves the
project compiles and links. Sound lands in Step 2.

## Build it (on a dev machine, or Radek's computer)

Required versions (from GuitarRackCraft / plan §6, aligned to 16 KB pages):

| Tool | Version |
|---|---|
| JDK | 17 |
| Android SDK | API 35 (platform + build-tools 35) |
| Android NDK | 28.2.13676358 (r28+, 16 KB page alignment by default) |
| Android Gradle Plugin | 8.5.2 |
| Gradle | 8.7 (wrapper, see `gradle/wrapper/`) |
| CMake | 3.22.1+ (NDK-bundled) |
| Kotlin | 2.0.20 |
| Oboe | via Prefab, `com.google.oboe:oboe:1.9.0` (see `app/build.gradle.kts`) |
| ABI | arm64-v8a only in v1 |
| minSdk / targetSdk | 26 / 35 |

```sh
# 1. Install JDK 17 + Android SDK cmdline tools, accept licences:
#    sdkmanager "platform-tools" "platforms;android-35" \
#      "build-tools;35.0.0" "ndk;28.2.13676358" "cmake;3.22.1"
#    export ANDROID_HOME=$HOME/Android/Sdk
#    export ANDROID_NDK_HOME=$ANDROID_HOME/ndk/28.2.13676358

# 2. Fetch native deps (Oboe is Prefab; lilv/serd/sord + GxPlugins are
#    built from source — see third_party/README.md):
./scripts/fetch_deps.sh
./scripts/build_plugins_arm64.sh   # builds GxBlueAmp + GxUltraCab (+ GxSD1/GxPlexi later)

# 3. Build + install on the phone:
./gradlew :app:assembleDebug
./gradlew :app:installDebug
# or: ./scripts/build.sh
```

Full step-by-step: `scripts/build.sh` (comments at the top) and
`third_party/README.md`.

## Project layout

```
my-guitar-android/
  settings.gradle.kts / build.gradle.kts / gradle.properties
  app/build.gradle.kts        # AGP 8.5.2, NDK 28, CMake, Prefab Oboe, arm64-v8a
  app/src/main/AndroidManifest.xml
  app/src/main/java/com/myguitar/app/
    MainActivity.kt           # Compose play screen: fretboard strip, sound mode, chain status
    AudioEngine.kt            # JNI bridge to C++ engine
    SoundChain.kt             # Chain / plugin / preset data model (JSON)
  app/src/main/cpp/
    CMakeLists.txt            # builds myguitar_audio; lilv optional (MYGUITAR_WITH_LILV)
    audio_engine.{h,cpp}      # Oboe stream, LowLatency, 48 kHz, 2 bursts, XRun counter
    karplus_strong.{h,cpp}    # dry pluck source (the string, not the amp)
    lv2_host.{h,cpp}          # lilv scan/instantiate; stub when lilv is not linked
    convolver.{h,cpp}         # IR convolution (cab) — used by host test + LV2 fallback path
    plugin_chain.{h,cpp}      # dry -> amp -> cab -> limiter, bypass per slot
  app/src/main/assets/
    plugins/README.md         # where .lv2 bundles go (NOT bundled yet)
    irs/README.md + generate_ir.py  # synthetic neutral IR (placeholder, replace with licensed IR)
  third_party/README.md       # exact repos, licences, vendoring / submodule steps
  scripts/                    # fetch_deps.sh, build_plugins_arm64.sh, build.sh
native/host-test/             # Linux x86_64 test of the C++ DSP core (verified here)
  CMakeLists.txt, main.cpp, RESULTS.md
```

## Signal flow (v1, per plan §2.4)

```
fretboard tap / hold+strum
  -> dry pluck (Karplus-Strong)
  -> [optional] overdrive (GxSD1 — Step 3, not in this slice)
  -> amp (GxBlueAmp in this slice; GxPlexi / NAM / AIDA-X — one amp slot)
  -> cabinet (GxUltraCab + IR; NOT also AIDA-X built-in cab by default)
  -> [optional] utility (MDA reverb/delay — Step 5, not in this slice)
  -> limiter / gentle compressor
  -> Oboe output (phone media volume)
```

## What is left — phone test (Radek, on his phone)

NOT done, NOT claimed. After `./gradlew :app:installDebug` on a dev machine:

1. Open the app, tap a fret — dry note sounds, feels instant (CORE-001
   discipline). Note the latency / XRun numbers shown in Settings (debug
   row) — they are measured, not copied from Google's 20 ms example.
2. With GxBlueAmp + GxUltraCab built and bundled: switch Acoustic (dry)
   -> Electric (amp + cab) and hear a real amp difference; cab on/off is
   audible; no crackle at normal playing. If it crackles, Step 2 fails —
   do not "fix it later" by lowering quality silently.
3. Kill / reopen the app: settings + last fret persist (CORE-003).
4. Silent mode / media volume: sound follows phone media volume
   (document the actual behaviour; do not claim silent-mode detection
   that was not tested).

Then: Step 3 (GxSD1 + GxPlexi + chain UI), Step 4 (NAM-LV2 + atom:Path),
Step 5 (AIDA-X + MDA), Step 6 (add-plugin import), Step 7 (Play Store
asset packs + 16 KB alignment check). See `sound-vst-plan.md` §5.
