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
    # lilv stack built by scripts/build_plugins_arm64.sh into
    # <project>/build/lv2-prefix (liblilv-0.a, libserd-0.a,
    # libsord-0.a, libsratom-0.a, libzix-0.a + lv2 headers).
    target_sources(myguitar_audio PRIVATE lv2_host_lilv.cpp)
    target_compile_definitions(myguitar_audio PRIVATE MYGUITAR_WITH_LILV)
    target_include_directories(myguitar_audio PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include/lilv-0
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include/serd-0
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include/sord-0
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include/sratom-0
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/include/zix-0
    )
    target_link_libraries(myguitar_audio
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/lib/liblilv-0.a
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/lib/libsratom-0.a
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/lib/libsord-0.a
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/lib/libserd-0.a
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../build/lv2-prefix/lib/libzix-0.a
        dl
    )
endif()
