#!/usr/bin/env bash
# build.sh — build + install the debug APK on the connected phone.
# Prereq: JDK 17, Android SDK API 35, NDK 28.2.13676358, ANDROID_HOME set.
#   sdkmanager "platform-tools" "platforms;android-35" \
#     "build-tools;35.0.0" "ndk;28.2.13676358" "cmake;3.22.1"
# Then: ./scripts/fetch_deps.sh && ./scripts/build_plugins_arm64.sh
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK directory}"
./gradlew :app:assembleDebug
ls -lh app/build/outputs/apk/debug/app-debug.apk
# Install on the connected phone (USB debugging / adb):
#   ./gradlew :app:installDebug
#   adb shell am start -n com.myguitar.app/.MainActivity
echo "APK built. Install with: ./gradlew :app:installDebug"
