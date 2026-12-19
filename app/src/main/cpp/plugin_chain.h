// Plugin chain: dry -> amp -> cab -> limiter -> output.
// v1 chain (plan §2.4), first slice = amp + cab only.
// Amp/cab are Lv2Plugin instances when lilv is linked; until then the
// chain is dry-only and reports that honestly (see plugin_chain.h).
// The PLACEHOLDER amp/cab in this file is for the Linux host test ONLY
// — it is a simple waveshaper + one-pole tone + IR convolution so the
// chain can be exercised end to end. It is NOT GxBlueAmp / GxUltraCab
// DSP and must never be presented as their sound.
#pragma once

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
    std::string error;        // non-empty when a plugin failed to load
};

class PluginChain {
public:
    void init(int sampleRate);
    void setMode(ChainMode mode) { mode_ = mode; }
    ChainMode mode() const { return mode_; }

    // Attach real LV2 plugins (called off the audio thread, before play).
    // Passing nullptr detaches that slot (falls back to dry for the slot).
    void setAmp(Lv2Plugin* amp) { amp_ = amp; }
    void setCab(Lv2Plugin* cab) { cab_ = cab; }
    void setIr(const std::vector<float>& ir) { convolver_.setIr(ir); }

    // Cab bypass (phone test: cab on/off must be audible). Bypass is
    // applied in process(), not by detaching the plugin.
    void setCabBypassed(bool bypassed) { cabBypassed_ = bypassed; }
    bool cabBypassed() const { return cabBypassed_; }

    // Placeholder amp/cab, host-test only. On Android this stays OFF
    // unless explicitly enabled for debugging — never as "the electric sound".
    void setPlaceholderAmpCab(bool enabled) { placeholder_ = enabled; }
    void setPlaceholderGain(float gain) { placeholderGain_ = gain; }

    // Process n mono samples in place. No allocation on this path.
    void process(float* data, int n);
    ChainStatus status() const;

private:
    float softClip(float x) const;
    int sampleRate_ = 48000;
    ChainMode mode_ = ChainMode::kDry;
    Lv2Plugin* amp_ = nullptr;  // owned by Lv2Host, not by this chain
    Lv2Plugin* cab_ = nullptr;
    Convolver convolver_;
    bool placeholder_ = false;
    // Built-in amp/cab gain staging, re-measured 2026-12-19 (Step 2):
    // the first-slice placeholder sat at RMS 0.90 / peak 1.00 — the
    // limiter was saturating almost all the time. Gain staging now:
    // dry pluck peaks ~0.7, amp input trim 0.7, amp drive 1.1 (not 2.0),
    // cab output trim 0.55, final limiter 0.85. Measured 2026-12-19:
    // electric RMS 0.2286, peak 0.9058, strum RMS 0.3967 — all host-test
    // checks pass (see native/host-test/RESULTS.md).
    float placeholderGain_ = 1.1f;
    float ampInputTrim_ = 0.7f;
    float cabOutputTrim_ = 0.55f;
    bool cabBypassed_ = false;
    float toneState_ = 0.0f;  // one-pole low-pass state (placeholder only)
};

}  // namespace myguitar
