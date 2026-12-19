// Karplus-Strong plucked string — dry source only.
#include "karplus_strong.h"

#include <algorithm>
#include <cmath>

namespace myguitar {

void PluckedString::init(double frequencyHz, int sampleRate) {
    const std::size_t maxLen = static_cast<std::size_t>(
        std::max(2, static_cast<int>(sampleRate / kMinFrequencyHz) + 1));
    ring_.assign(maxLen, 0.0f);
    setFrequency(frequencyHz, sampleRate);
}

void PluckedString::setFrequency(double frequencyHz, int sampleRate) {
    if (ring_.empty()) return;
    const double safeFreq = frequencyHz > kMinFrequencyHz ? frequencyHz : kMinFrequencyHz;
    const std::size_t requested = static_cast<std::size_t>(
        std::max(2, static_cast<int>(sampleRate / safeFreq)));
    len_ = std::min(requested, ring_.size());
    std::fill(ring_.begin(), ring_.begin() + static_cast<std::ptrdiff_t>(len_), 0.0f);
    pos_ = 0;
    // Higher notes decay a little faster, like a real string.
    decay_ = 0.996f - static_cast<float>(safeFreq) * 0.000002f;
    active_ = false;
}

void PluckedString::trigger(float velocity) {
    if (len_ == 0 || ring_.empty()) return;
    const float capped = std::clamp(velocity, 0.0f, kMaxPluckVelocity);
    // Deterministic noise burst excitation (zero allocation).
    for (std::size_t i = 0; i < len_; ++i) {
        seed_ = seed_ * 1664525u + 1013904223u;
        ring_[i] =
            (static_cast<float>((seed_ >> 16) & 0x7FFF) / 16384.0f - 1.0f) *
            capped;
    }
    pos_ = 0;
    active_ = true;
}

void PluckedString::process(float* out, int n) {
    if (!active_ || len_ == 0 || ring_.empty()) return;
    const std::size_t len = len_;
    for (int i = 0; i < n; ++i) {
        const float cur = ring_[pos_];
        const float nxt = ring_[(pos_ + 1) % len];
        out[i] += cur;
        // Karplus-Strong: average with the next sample, apply decay.
        ring_[pos_] = decay_ * blend_ * (cur + nxt);
        pos_ = (pos_ + 1) % len;
    }
    // Stop when the ring has decayed below audibility (cheap check).
    float peak = 0.0f;
    for (std::size_t i = 0; i < len; ++i) peak = std::max(peak, std::fabs(ring_[i]));
    if (peak < 0.0005f) active_ = false;
}

void StringBank::init(int sampleRate) {
    sampleRate_ = sampleRate;
    for (auto& s : strings_) s.init(82.41, sampleRate);  // E2 default.
}

void StringBank::pluck(int stringIndex, double frequencyHz, float velocity) {
    if (stringIndex < 0 || stringIndex >= kNumStrings) return;
    // Zero allocation: ring_ was pre-sized in init().
    strings_[stringIndex].setFrequency(frequencyHz, sampleRate_);
    strings_[stringIndex].trigger(velocity);
}

void StringBank::process(float* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = 0.0f;
    for (auto& s : strings_) s.process(out, n);
}

void StringBank::stopAll() {
    for (auto& s : strings_) s.setFrequency(82.41, sampleRate_);
}

}  // namespace myguitar
