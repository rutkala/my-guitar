package com.myguitar.app

// JNI bridge to the C++ audio engine (app/src/main/cpp/audio_engine).
// pluck()/setElectric()/setCabBypassed() are lock-free / atomic on the native
// side. loadPlugins() does file scanning/instantiation and must be called off
// the audio thread while stopped (before start()).
class AudioEngine {
    companion object {
        init {
            System.loadLibrary("myguitar_audio")
        }
    }

    external fun nativeLoadPlugins(pluginDir: String): Boolean
    external fun nativeStart(): Boolean
    external fun nativeStop()
    external fun nativePluck(stringIndex: Int, frequencyHz: Double, velocity: Float)
    external fun nativeSetElectric(electric: Boolean)
    external fun nativeSetIr(ir: FloatArray)
    external fun nativeXrunCount(): Int
    external fun nativeStatusText(): String
    external fun nativeSetCabBypassed(bypassed: Boolean)
    external fun nativeLatencyMs(): Int

    fun loadPlugins(pluginDir: String): Boolean = nativeLoadPlugins(pluginDir)
    fun start(): Boolean = nativeStart()
    fun stop() = nativeStop()
    fun pluck(stringIndex: Int, frequencyHz: Double, velocity: Float = 0.2f) =
        nativePluck(stringIndex, frequencyHz, velocity)
    fun setElectric(electric: Boolean) = nativeSetElectric(electric)
    fun setCabBypassed(bypassed: Boolean) = nativeSetCabBypassed(bypassed)
    fun latencyMs(): Int = nativeLatencyMs()
}
