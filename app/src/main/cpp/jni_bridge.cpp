// JNI bridge — implements the native methods declared in AudioEngine.kt.
// Keep this thin: no allocation, no file I/O here; the engine owns state.
#include <jni.h>

#include <string>
#include <vector>

#include "audio_engine.h"

namespace {
myguitar::AudioEngine g_engine;
}

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_myguitar_app_AudioEngine_nativeLoadPlugins(JNIEnv* env, jobject,
                                                    jstring pluginDir) {
    if (!pluginDir) return JNI_FALSE;
    const char* chars = env->GetStringUTFChars(pluginDir, nullptr);
    if (!chars) return JNI_FALSE;
    std::string dir(chars);
    env->ReleaseStringUTFChars(pluginDir, chars);
    return g_engine.loadPlugins(dir) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_myguitar_app_AudioEngine_nativeStart(JNIEnv*, jobject) {
    return g_engine.start() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_myguitar_app_AudioEngine_nativeStop(JNIEnv*, jobject) {
    g_engine.stop();
}

JNIEXPORT void JNICALL
Java_com_myguitar_app_AudioEngine_nativePluck(JNIEnv*, jobject, jint stringIndex,
                                              jdouble frequencyHz,
                                              jfloat velocity) {
    g_engine.pluck(static_cast<int>(stringIndex),
                   static_cast<double>(frequencyHz),
                   static_cast<float>(velocity));
}

JNIEXPORT void JNICALL
Java_com_myguitar_app_AudioEngine_nativeSetCabBypassed(JNIEnv*, jobject,
                                                       jboolean bypassed) {
    g_engine.setCabBypassed(bypassed == JNI_TRUE);
}

JNIEXPORT jint JNICALL
Java_com_myguitar_app_AudioEngine_nativeLatencyMs(JNIEnv*, jobject) {
    return g_engine.measuredLatencyMs();
}

JNIEXPORT void JNICALL
Java_com_myguitar_app_AudioEngine_nativeSetElectric(JNIEnv*, jobject,
                                                    jboolean electric) {
    g_engine.setMode(electric == JNI_TRUE ? myguitar::ChainMode::kElectric
                                          : myguitar::ChainMode::kDry);
}

JNIEXPORT void JNICALL
Java_com_myguitar_app_AudioEngine_nativeSetIr(JNIEnv* env, jobject,
                                              jfloatArray ir) {
    const jsize n = env->GetArrayLength(ir);
    std::vector<float> vec(static_cast<std::size_t>(n));
    env->GetFloatArrayRegion(ir, 0, n, vec.data());
    g_engine.setIr(vec);
}

JNIEXPORT jint JNICALL
Java_com_myguitar_app_AudioEngine_nativeXrunCount(JNIEnv*, jobject) {
    return g_engine.xrunCount();
}

JNIEXPORT jstring JNICALL
Java_com_myguitar_app_AudioEngine_nativeStatusText(JNIEnv* env, jobject) {
    return env->NewStringUTF(g_engine.statusText().c_str());
}

}  // extern "C"
