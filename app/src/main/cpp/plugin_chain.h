// Plugin chain: dry -> (-12 dB) -> amp -> (-6 dB) -> cab -> (-6 dB)
// -> immediate-attack -1 dBFS gain limiter -> output.
// v1 chain (plan §2.4), first slice = amp + cab only.
// Amp/cab are real Lv2Plugin instances when lilv is linked and bundles
// are present. When a plugin is missing, the placeholder electric
// fallback is DISABLED: the chain passes dry audio through and reports
// the missing plugin honestly in status().
#pragma once

#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

#include "convolver.h"
#include "lv2_host.h"

namespace myguitar {

enum class ChainMode { kDry, kElectric };

struct ChainStatus {
    ChainMode mode = ChainMode::kDry;
    bool ampLoaded = false;   // a real LV2 amp is instantiated
    bool cabLoaded = false;   // a real LV2 cab is instantiated
    std::string ampName;      // e.g. "GxBlueAmp" when loaded, else ""
    std::string cabName;      // e.g. "GxUltraCab" when loaded, else ""
    std::string error;        // non-empty when a plugin is missing / failed to load
};

class PluginChain {
public:
    // Step 2 gain staging (linear ratios; no makeup gain).
    // Note: pluck velocity cap (0.2) is enforced in PluckedString / AudioEngine.
    static constexpr float kPreAmpGain = 0.25118864f;      // -12 dB
    static constexpr float kPostAmpGain = 0.50118723f;     // -6 dB
    static constexpr float kPostCabGain = 0.50118723f;     // -6 dB
    static constexpr float kLimiterCeiling = 0.89125094f;  // -1 dBFS
    static constexpr float kLimiterReleaseSec = 0.050f;    // 50 ms release

    void init(int sampleRate);
    void setMode(ChainMode mode) {
        mode_.store(mode, std::memory_order_release);
    }
    ChainMode mode() const { return mode_.load(std::memory_order_acquire); }

    // Attach real LV2 plugins (called off the audio thread, while stopped).
    // Passing nullptr detaches that slot (passes dry audio for the slot).
    void setAmp(Lv2Plugin* amp) {
        amp_.store(amp, std::memory_order_release);
    }
    void setCab(Lv2Plugin* cab) {
        cab_.store(cab, std::memory_order_release);
    }
    void setLoadError(const std::string& error);
    void setIr(const std::vector<float>& ir) { convolver_.setIr(ir); }

    // Cab bypass (phone test: cab on/off must be audible). Bypass is
    // applied in process(), not by detaching the plugin.
    void setCabBypassed(bool bypassed) {
        cabBypassed_.store(bypassed, std::memory_order_release);
    }
    bool cabBypassed() const {
        return cabBypassed_.load(std::memory_order_acquire);
    }

    // Deprecated: placeholder electric fallback is disabled so missing
    // plugins pass dry audio and are reported honestly.
    void setPlaceholderAmpCab(bool /*enabled*/) {}
    void setPlaceholderGain(float /*gain*/) {}

    // Process n mono samples in place. Lock-free, no allocation.
    void process(float* data, int n);
    ChainStatus status() const;

private:
    void applyLimiter(float* data, int n);

    int sampleRate_ = 48000;
    std::atomic<ChainMode> mode_{ChainMode::kDry};
    std::atomic<Lv2Plugin*> amp_{nullptr};  // owned by AudioEngine, not by this chain
    std::atomic<Lv2Plugin*> cab_{nullptr};
    Convolver convolver_;
    std::atomic<bool> cabBypassed_{false};
    float limiterGain_ = 1.0f;
    float limiterReleaseCoeff_ = 0.999583f;  // recomputed in init() from sampleRate_
    mutable std::mutex errorMutex_;
    std::string loadError_;
};

}  // namespace myguitar
