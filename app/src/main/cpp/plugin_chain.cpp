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
        for (int i = 0; i < n; ++i) data[i] = softClip(data[i] * 0.85f);
        return;
    }
    // Electric: amp slot, then cab slot, then limiter.
    // Until a real LV2 amp/cab is loaded, the built-in amp/cab below is
    // the electric voice on the phone — it is NOT GxBlueAmp / GxUltraCab
    // DSP, and the UI must say so. It exists so Step 2 can actually
    // sound while the GxPlugins arm64 build is being proven; when lilv
    // loads a real plugin, that plugin takes the slot and this fallback
    // is not used for that slot.
    if (amp_ != nullptr) {
        amp_->process(data, n);
    } else {
        // Built-in amp: input trim, gentle drive, one-pole tone.
        for (int i = 0; i < n; ++i) {
            float x = data[i] * ampInputTrim_ * placeholderGain_;
            x = softClip(x);
            // One-pole low-pass, ~4 kHz at 48 kHz.
            toneState_ += 0.35f * (x - toneState_);
            data[i] = toneState_;
        }
    }
    if (!cabBypassed_) {
        if (cab_ != nullptr) {
            cab_->process(data, n);
        } else if (convolver_.hasIr()) {
            convolver_.process(data, n);
            for (int i = 0; i < n; ++i) data[i] *= cabOutputTrim_;
        }
    }
    for (int i = 0; i < n; ++i) data[i] = softClip(data[i] * 0.85f);
}

ChainStatus PluginChain::status() const {
    ChainStatus s;
    s.mode = mode_;
    s.ampLoaded = amp_ != nullptr;
    s.cabLoaded = cab_ != nullptr;
    s.ampName = amp_ != nullptr ? amp_->name() : "";
    s.cabName = cab_ != nullptr ? cab_->name() : "";
    if (mode_ == ChainMode::kElectric && amp_ == nullptr && cab_ == nullptr) {
        // Built-in amp/cab voice (not GxBlueAmp/GxUltraCab DSP) — the
        // electric sound on the phone until the LV2 bundles are proven
        // in CI. Not an error, but the UI must label it as built-in.
        s.error.clear();
    }
    return s;
}

}  // namespace myguitar
