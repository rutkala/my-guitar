// my-guitar native app — MOD-SOUND-001 first slice.
// minSdk 26 (Android 8.0, matches GuitarRackCraft), targetSdk 35.
// arm64-v8a only in v1. Oboe via Prefab. lilv is linked from the
// vendored build in third_party (see CMakeLists.txt); if it is absent
// the C++ host compiles as a stub and the app runs dry-only.
plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.myguitar.app"
    compileSdk = 35
    // NDK 28.2.13676358 — 16 KB page alignment by default.
    // Must be set on android.ndkVersion (defaultConfig.ndk.version is ignored by AGP).
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "com.myguitar.app"
        minSdk = 26
        targetSdk = 35
        versionCode = 1
        versionName = "0.2.0-sound-slice-2"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"

        ndk {
            abiFilters += "arm64-v8a"
        }

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++17"
                // Enable lilv only when -PwithLilv=true AND build/lv2-prefix exists.
                val wantLilv = project.findProperty("withLilv")?.toString()?.toBoolean() == true
                val lv2PrefixDir = rootProject.file("build/lv2-prefix")
                val lv2LilvArchive = rootProject.file("build/lv2-prefix/lib/liblilv-0.a")
                val withLilv = wantLilv && lv2PrefixDir.isDirectory && lv2LilvArchive.isFile
                if (wantLilv && !withLilv) {
                    logger.warn(
                        "MYGUITAR_WITH_LILV requested (-PwithLilv=true) but " +
                            "build/lv2-prefix (with lib/liblilv-0.a) was not found; " +
                            "building with MYGUITAR_WITH_LILV=OFF"
                    )
                }
                arguments += if (withLilv) "-DMYGUITAR_WITH_LILV=ON" else "-DMYGUITAR_WITH_LILV=OFF"
                // Oboe via Prefab requires the shared STL; the default
                // static STL fails CMake configure with CXX1212
                // ("User is using a static STL but library requires a
                // shared STL [//oboe/oboe]").
                arguments += "-DANDROID_STL=c++_shared"
            }
        }
    }

    buildFeatures {
        compose = true
        prefab = true
    }

    composeOptions {
        kotlinCompilerExtensionVersion = "2.0.20"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.09.00")
    implementation(composeBom)
    androidTestImplementation(composeBom)

    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.activity:activity-compose:1.9.2")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.5")
    // Oboe low-latency audio, via Prefab (Apache-2.0).
    implementation("com.google.oboe:oboe:1.9.0")
    debugImplementation("androidx.compose.ui:ui-tooling")
}
