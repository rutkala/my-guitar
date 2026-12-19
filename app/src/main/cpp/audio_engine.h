// Audio engine — Oboe output stream + dry pluck source + LV2 chain.
// Latency rules (plan §2.3): PerformanceMode::LowLatency, 48 kHz,
// buffer = 2 bursts after opening, XRun counter exposed to Settings.
// No allocation, no file I/O, no lock on the audio callback thread
// (plucks cross from the UI thread via a pending queue, applied at
// the start of a callback block).
// On this Linux host-test build Oboe is absent; audio_engine is
// guarded so the DSP core can be tested without Android (see
// host-test/main.cpp, which drives StringBank + PluginChain directly).
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifdef __ANDROID__
#include <oboe/Oboe.h>
#endif

#include "karplus_strong.h"
#include "lv2_host.h"
#include "plugin_chain.h"

namespace myguitar {

#ifdef __ANDROID__
class AudioEngine : public oboe::AudioStreamDataCallback,
                    public oboe::AudioStreamErrorCallback {
#else
class AudioEngine {
#endif
public:
    AudioEngine() {
        strings_.init(48000);
        chain_.init(48000);
    }
    ~AudioEngine();

    // Start the Oboe stream (Android only). Returns false + error on failure.
    bool start();
    void stop();
    bool isRunning() const { return running_; }

    // Called from UI thread (JNI). Safe: only enqueues a pending pluck.
    void pluck(int stringIndex, double frequencyHz, float velocity = 1.0f);
    void setMode(ChainMode mode);
    void setCabBypassed(bool bypassed);
    bool cabBypassed() const { return chain_.cabBypassed(); }
    void setIr(const std::vector<float>& ir);

    // Measured values — shown in Settings, never invented.
    // On Android these come from the Oboe stream; here they are 0 until measured.
    int xrunCount() const { return xruns_; }
    int measuredLatencyFrames() const { return latencyFrames_; }
    int measuredLatencyMs() const {
        return sampleRate_ > 0 ? latencyFrames_ * 1000 / sampleRate_ : 0;
    }
    std::string statusText() const;

    // Audio callback entry (Oboe calls this on its thread on Android).
    // Also used by the host test to render offline.
    void render(float* out, int numFrames);

#ifdef __ANDROID__
    // oboe::AudioStreamDataCallback
    oboe::DataCallbackResult onAudioReady(
        oboe::AudioStream* stream, void* audioData, int32_t numFrames) override;
    // oboe::AudioStreamErrorCallback
    void onErrorBeforeClose(oboe::AudioStream* stream, oboe::Result error) override;
    void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;
#endif

private:
    struct PendingPluck {
        int stringIndex;
        double frequencyHz;
        float velocity;
    };
    void applyPendingPlucks();  // audio-thread side: init + trigger strings

    StringBank strings_;
    PluginChain chain_;
    Lv2Host* lv2Host_ = nullptr;
    bool running_ = false;
    int xruns_ = 0;
    int latencyFrames_ = 0;  // 0 = not measured yet on this device
    int sampleRate_ = 48000;
    std::string error_;
    std::mutex pendingMutex_;
    std::vector<PendingPluck> pendingPlucks_;
#ifdef __ANDROID__
    std::shared_ptr<oboe::AudioStream> stream_;
#endif
};

}  // namespace myguitar
