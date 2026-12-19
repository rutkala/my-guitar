// Plugin chain — see plugin_chain.h for the honesty rules.
#include "plugin_chain.h"

#include <algorithm>
#include <cmath>

namespace myguitar {

void PluginChain::init(int sampleRate) {
    sampleRate_ = sampleRate > 0 ? sampleRate : 48000;
    convolver_.reset();
    limiterGain_ = 1.0f;
    limiterReleaseCoeff_ = std::exp(
        -1.0f / (kLimiterReleaseSec * static_cast<float>(sampleRate_)));
}

void PluginChain::setLoadError(const std::string& error) {
    std::lock_guard<std::mutex> lock(errorMutex_);
    loadError_ = error;
}

void PluginChain::applyLimiter(float* data, int n) {
    // Immediate-attack gain limiter at -1 dBFS, no makeup gain.
    // Replaces the tanh placeholder limiter so peaks are caught without
    // waveshaping distortion below threshold.
    for (int i = 0; i < n; ++i) {
        float x = data[i];
        if (!std::isfinite(x)) {
            data[i] = 0.0f;
            continue;
        }
        const float absX = std::fabs(x);
        const float targetGain =
            absX > kLimiterCeiling ? (kLimiterCeiling / absX) : 1.0f;
        if (targetGain < limiterGain_) {
            limiterGain_ = targetGain;  // immediate attack
        } else {
            limiterGain_ =
                targetGain + limiterReleaseCoeff_ * (limiterGain_ - targetGain);
        }
        data[i] = x * limiterGain_;
    }
}

void PluginChain::process(float* data, int n) {
    const ChainMode mode = mode_.load(std::memory_order_acquire);
    if (mode == ChainMode::kDry) {
        applyLimiter(data, n);
        return;
    }

    // Electric: real LV2 amp and cab only. When either plugin is missing,
    // pass audio dry for that slot (placeholder fallback disabled) and
    // report the missing plugin in status().
    Lv2Plugin* amp = amp_.load(std::memory_order_acquire);
    if (amp != nullptr) {
        for (int i = 0; i < n; ++i) data[i] *= kPreAmpGain;  // -12 dB
        amp->process(data, n);
        for (int i = 0; i < n; ++i) data[i] *= kPostAmpGain;  // -6 dB
    }

    if (!cabBypassed_.load(std::memory_order_acquire)) {
        Lv2Plugin* cab = cab_.load(std::memory_order_acquire);
        if (cab != nullptr) {
            cab->process(data, n);
            for (int i = 0; i < n; ++i) data[i] *= kPostCabGain;  // -6 dB
        }
    }

    applyLimiter(data, n);
}

ChainStatus PluginChain::status() const {
    ChainStatus s;
    s.mode = mode_.load(std::memory_order_acquire);
    Lv2Plugin* amp = amp_.load(std::memory_order_acquire);
    Lv2Plugin* cab = cab_.load(std::memory_order_acquire);
    s.ampLoaded = amp != nullptr;
    s.cabLoaded = cab != nullptr;
    s.ampName = amp != nullptr ? amp->name() : "";
    s.cabName = cab != nullptr ? cab->name() : "";

    std::string extraError;
    {
        std::lock_guard<std::mutex> lock(errorMutex_);
        extraError = loadError_;
    }

    if (!s.ampLoaded || !s.cabLoaded) {
        std::string missing;
        if (!s.ampLoaded) missing += "GxBlueAmp";
        if (!s.cabLoaded) {
            if (!missing.empty()) missing += ", ";
            missing += "GxUltraCab";
        }
        if (s.mode == ChainMode::kElectric) {
            s.error = "missing: " + missing + " (passing dry audio)";
            if (!extraError.empty()) s.error += " — " + extraError;
        }
    }
    return s;
}

}  // namespace myguitar
