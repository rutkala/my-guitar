# myguitar_audio — native sound engine (C++17, Oboe, lilv optional).
# Builds on Android via Gradle/NDK. The Linux host test uses its own
# CMakeLists.txt in native/host-test/ and does NOT use this file.
cmake_minimum_required(VERSION 3.22.1)
project(myguitar_audio)

option(MYGUITAR_WITH_LILV "Link lilv LV2 host (needs vendored lilv/serd/sord)" OFF)

add_library(myguitar_audio SHARED
    audio_engine.cpp
    jni_bridge.cpp
    karplus_strong.cpp
    lv2_host.cpp
    plugin_chain.cpp
    convolver.cpp
)

target_include_directories(myguitar_audio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Oboe via Prefab (app/build.gradle.kts enables prefab = true).
find_package(oboe REQUIRED CONFIG)
target_link_libraries(myguitar_audio
    oboe::oboe
    android
    log
)

if(MYGUITAR_WITH_LILV)
    # Vendored lilv/serd/sord from third_party/ (scripts/fetch_deps.sh).
    # lv2_host_lilv.cpp is added by that script's CMake fragment; it is
    # NOT in this repo until lilv is vendored, so this branch fails
    # loudly rather than silently building a stub and calling it LV2.
    target_compile_definitions(myguitar_audio PRIVATE MYGUITAR_WITH_LILV)
    message(FATAL_ERROR
        "MYGUITAR_WITH_LILV=ON but lv2_host_lilv.cpp is not vendored yet. "
        "Run scripts/fetch_deps.sh first (see third_party/README.md).")
endif()
