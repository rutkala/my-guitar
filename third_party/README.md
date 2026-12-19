# Native dependencies — exact repos, licences, vendoring steps.
# Nothing in this folder is vendored yet in this delivery. Run
# scripts/fetch_deps.sh on a dev machine to populate it.
# GPL note: GxPlugins (GPL-3.0), AIDA-X (GPL-3.0-or-later) and
# GuitarRackCraft (GPLv3) are GPL. Radek approved open-source GPL for
# my-guitar on 2026-12-19, so in-process bundling is approved.
# Keep every LICENSE file with the code it covers.

## Oboe (Apache-2.0) — via Prefab, no vendoring
`com.google.oboe:oboe:1.9.0` in app/build.gradle.kts. No source needed.

## lilv + serd + sord (ISC, for lilv; serd/sord ISC) — LV2 host
Reference: atsushieno's Android forks (used by GuitarRackCraft):
- https://github.com/atsushieno/lilv/tree/android
- https://github.com/atsushieno/serd/tree/android
- https://github.com/atsushieno/sord/tree/android
Build for arm64-v8a with the NDK (CMake, see GuitarRackCraft
3rd_party/README.md). Pin the commit you build and record it in
`third_party/VERSIONS.md` at build time. Then implement
`app/src/main/cpp/lv2_host_lilv.cpp` (interface in lv2_host.h) and
flip `-DMYGUITAR_WITH_LILV=ON` in app/build.gradle.kts.

## GxPlugins.lv2 (GPL-3.0) — first set only in v1
- https://github.com/brummer10/GxPlugins.lv2
- First set: GxSD1, GxPlexi, GxBlueAmp, GxUltraCab, GxMicroAmp.
  Step 2 needs only GxBlueAmp + GxUltraCab.
- Each plugin is its own submodule; build each `.lv2` bundle for
  arm64-v8a (see scripts/build_plugins_arm64.sh). Do NOT use the
  deprecated `aap-lv2-guitarix` AAP port (cerbero, unmaintained).
- Copy the built bundles to `app/src/main/assets/plugins/` (or a Play
  Asset Pack in Step 7). Record the exact commit in VERSIONS.md.

## NAM-LV2 (MIT plugin) — Step 4
- https://github.com/mikeoliphant/neural-amp-modeler-lv2
- Needs atom:Path host support (lv2_host_lilv.cpp). Models (.nam)
  from TONE3000 — each model has its own terms; record per model.

## AIDA-X (GPL-3.0-or-later) — Step 5
- https://github.com/AidaDSP/AIDA-X — RTNeural JSON models.

## MDA (GPL, verify per plugin) — Step 5, utility only
- aap-lv2-mda via https://github.com/atsushieno/aap-core (MIT) /
  https://github.com/atsushieno/aap-lv2 — reverb/delay after the cab.

## Reference implementation to study first
- https://github.com/Varcain/GuitarRackCraft (GPLv3) — Kotlin/Compose +
  C++17 + Oboe + lilv, 120+ LV2, `docs/adding-a-plugin.md`.
  Study it; do not copy code without keeping licence/attribution.
