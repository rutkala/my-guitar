// Audio engine — Oboe output stream + dry pluck source + LV2 chain.
// Latency rules (plan §2.3): PerformanceMode::LowLatency, 48 kHz,
// buffer = 2 bursts after opening, XRun counter exposed to Settings.
// No allocation, no file I/O, no lock on the audio callback thread.
// On this Linux host-test build Oboe is absent; audio_engine is
// guarded so the DSP core can be tested without Android (see
// host-test/main.cpp, which drives StringBank + PluginChain directly).
#pragma once

#include <string>

#include "karplus_strong.h"
#include "lv2_host.h"
#include "plugin_chain.h"

namespace myguitar {

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();

    // Start the Oboe stream (Android only). Returns false + error on failure.
    bool start();
    void stop();
    bool isRunning() const { return running_; }

    // Called from UI thread (JNI). Safe: only writes lock-free state.
    void pluck(int stringIndex, double frequencyHz, float velocity = 1.0f);
    void setMode(ChainMode mode);
    void setIr(const std::vector<float>& ir);

    // Measured values — shown in Settings, never invented.
    // On Android these come from the Oboe stream; here they are 0 until measured.
    int xrunCount() const { return xruns_; }
    int measuredLatencyFrames() const { return latencyFrames_; }
    std::string statusText() const;

    // Audio callback entry (Oboe calls this on its thread on Android).
    // Also used by the host test to render offline.
    void render(float* out, int numFrames);

private:
    StringBank strings_;
    PluginChain chain_;
    Lv2Host* lv2Host_ = nullptr;
    bool running_ = false;
    int xruns_ = 0;
    int latencyFrames_ = 0;  // 0 = not measured yet on this device
    int sampleRate_ = 48000;
    std::string error_;
};

}  // namespace myguitar
