# LV2 plugin bundles go here — NOT bundled yet in this delivery.
#
# Step 2 needs:
#   GxBlueAmp.lv2/   (GxBlueAmp.so arm64-v8a + manifest.ttl + GxBlueAmp.ttl)
#   GxUltraCab.lv2/  (GxUltraCab.so arm64-v8a + manifest.ttl + GxUltraCab.ttl)
# Step 3 adds GxSD1.lv2/ + GxPlexi.lv2/ (+ GxMicroAmp.lv2/).
#
# Build them with scripts/build_plugins_arm64.sh on a dev machine.
# Until they are here, the app runs dry-only and says so in the UI.
# Do not put a Windows .dll / .vst3 or an x86_64 .so here — the import
# validation (Step 6) rejects them, and lilv will not load them on arm64.
