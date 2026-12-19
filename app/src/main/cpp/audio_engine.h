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

#include <array>
#include <atomic>
#include <cstddef>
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

    // Load GxBlueAmp + GxUltraCab from pluginDir (copied from assets/plugins
    // to filesDir/plugins). Must be called OFF the audio thread while stopped.
    // Returns true if both plugins loaded.
    bool loadPlugins(const std::string& pluginDir);

    // Start the Oboe stream (Android only). Returns false + error on failure.
    bool start();
    void stop();
    bool isRunning() const { return running_.load(std::memory_order_acquire); }

    // Called from UI thread (JNI). Lock-free: writes to a fixed SPSC ring buffer.
    void pluck(int stringIndex, double frequencyHz, float velocity = 1.0f);
    void setMode(ChainMode mode);
    void setCabBypassed(bool bypassed);
    bool cabBypassed() const { return chain_.cabBypassed(); }
    void setIr(const std::vector<float>& ir);

    // Measured values — shown in Settings, never invented.
    // On Android these come from the Oboe stream; here they are 0 until measured.
    int xrunCount() const { return xruns_.load(std::memory_order_acquire); }
    int measuredLatencyFrames() const {
        return latencyFrames_.load(std::memory_order_acquire);
    }
    int measuredLatencyMs() const {
        const int sr = sampleRate_.load(std::memory_order_acquire);
        const int frames = latencyFrames_.load(std::memory_order_acquire);
        return sr > 0 ? frames * 1000 / sr : 0;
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
        int stringIndex = 0;
        double frequencyHz = 0.0;
        float velocity = 0.0f;
    };
    static constexpr std::size_t kPluckQueueCapacity = 64;  // power of 2
    void applyPendingPlucks();  // audio-thread side: lock-free, no alloc
    bool instantiatePluginsForRate(int sampleRate);
    void setError(const std::string& msg);
    std::string getError() const;

    StringBank strings_;
    PluginChain chain_;
    Lv2Host* lv2Host_ = nullptr;
    std::unique_ptr<Lv2Plugin> ampPlugin_;
    std::unique_ptr<Lv2Plugin> cabPlugin_;
    std::string pluginDir_;
    int loadedPluginRate_ = 0;
    std::atomic<bool> running_{false};
    std::atomic<int> xruns_{0};
    std::atomic<int> latencyFrames_{0};  // 0 = not measured yet on this device
    std::atomic<int> sampleRate_{48000};
    mutable std::mutex errorMutex_;
    std::string error_;

    // Lock-free single-producer (UI/JNI) / single-consumer (audio) ring buffer.
    std::array<PendingPluck, kPluckQueueCapacity> pluckQueue_{};
    std::atomic<std::size_t> pluckWrite_{0};
    std::atomic<std::size_t> pluckRead_{0};
#ifdef __ANDROID__
    std::shared_ptr<oboe::AudioStream> stream_;
#endif
};

}  // namespace myguitar
