// Plugin chain — see plugin_chain.h for the honesty rules.
#include "plugin_chain.h"

#include <algorithm>
#include <cmath>

namespace myguitar {

void PluginChain::init(int sampleRate) {
    sampleRate_ = sampleRate;
    convolver_.reset();
    toneState_ = 0.0f;
}

float PluginChain::softClip(float x) const {
    // tanh soft clip — placeholder amp only, and final limiter.
    return std::tanh(x);
}

void PluginChain::process(float* data, int n) {
    if (mode_ == ChainMode::kDry) {
        // Dry: just the limiter (strums must not clip).
        for (int i = 0; i < n; ++i) data[i] = softClip(data[i] * 0.9f);
        return;
    }
    // Electric: amp slot, then cab slot, then limiter.
    if (amp_ != nullptr) {
        amp_->process(data, n);
    } else if (placeholder_) {
        // PLACEHOLDER ONLY (host test). Simple drive + tone, NOT GxBlueAmp.
        for (int i = 0; i < n; ++i) {
            float x = data[i] * placeholderGain_;
            x = softClip(x);
            // One-pole low-pass, ~4 kHz at 48 kHz.
            toneState_ += 0.35f * (x - toneState_);
            data[i] = toneState_;
        }
    }
    if (cab_ != nullptr) {
        cab_->process(data, n);
    } else if (placeholder_ && convolver_.hasIr()) {
        convolver_.process(data, n);
    }
    for (int i = 0; i < n; ++i) data[i] = softClip(data[i] * 0.9f);
}

ChainStatus PluginChain::status() const {
    ChainStatus s;
    s.mode = mode_;
    s.ampLoaded = amp_ != nullptr;
    s.cabLoaded = cab_ != nullptr;
    s.ampName = amp_ != nullptr ? amp_->name() : "";
    s.cabName = cab_ != nullptr ? cab_->name() : "";
    if (mode_ == ChainMode::kElectric && amp_ == nullptr && cab_ == nullptr &&
        !placeholder_) {
        s.error =
            "No LV2 amp/cab loaded — playing dry. Build GxBlueAmp + "
            "GxUltraCab for arm64 (scripts/build_plugins_arm64.sh).";
    }
    return s;
}

}  // namespace myguitar
