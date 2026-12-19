package com.myguitar.app

// JNI bridge to the C++ audio engine (app/src/main/cpp/audio_engine).
// All calls are UI-thread safe by design: the native side only writes
// lock-free state from pluck()/setMode(). No file I/O on the audio thread.
class AudioEngine {
    companion object {
        init {
            System.loadLibrary("myguitar_audio")
        }
    }

    external fun nativeStart(): Boolean
    external fun nativeStop()
    external fun nativePluck(stringIndex: Int, frequencyHz: Double, velocity: Float)
    external fun nativeSetElectric(electric: Boolean)
    external fun nativeSetIr(ir: FloatArray)
    external fun nativeXrunCount(): Int
    external fun nativeStatusText(): String
    external fun nativeSetCabBypassed(bypassed: Boolean)
    external fun nativeLatencyMs(): Int

    fun start(): Boolean = nativeStart()
    fun stop() = nativeStop()
    fun pluck(stringIndex: Int, frequencyHz: Double, velocity: Float = 1f) =
        nativePluck(stringIndex, frequencyHz, velocity)
    fun setElectric(electric: Boolean) = nativeSetElectric(electric)
    fun setCabBypassed(bypassed: Boolean) = nativeSetCabBypassed(bypassed)
    fun latencyMs(): Int = nativeLatencyMs()
}
