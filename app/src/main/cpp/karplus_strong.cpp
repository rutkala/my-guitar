// Karplus-Strong plucked string — dry source only.
#include "karplus_strong.h"

#include <algorithm>
#include <cmath>

namespace myguitar {

void PluckedString::init(double frequencyHz, int sampleRate) {
    const int len = std::max(2, static_cast<int>(sampleRate / frequencyHz));
    ring_.assign(static_cast<std::size_t>(len), 0.0f);
    pos_ = 0;
    // Higher notes decay a little faster, like a real string.
    decay_ = 0.996f - static_cast<float>(frequencyHz) * 0.000002f;
    active_ = false;
}

void PluckedString::trigger(float velocity) {
    if (ring_.empty()) return;
    // Deterministic noise burst excitation.
    for (auto& s : ring_) {
        seed_ = seed_ * 1664525u + 1013904223u;
        s = (static_cast<float>((seed_ >> 16) & 0x7FFF) / 16384.0f - 1.0f) *
            velocity;
    }
    pos_ = 0;
    active_ = true;
}

void PluckedString::process(float* out, int n) {
    if (!active_ || ring_.empty()) return;
    const std::size_t len = ring_.size();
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
    for (float s : ring_) peak = std::max(peak, std::fabs(s));
    if (peak < 0.0005f) active_ = false;
}

void StringBank::init(int sampleRate) {
    sampleRate_ = sampleRate;
    for (auto& s : strings_) s.init(82.41, sampleRate);  // E2 default.
}

void StringBank::pluck(int stringIndex, double frequencyHz, float velocity) {
    if (stringIndex < 0 || stringIndex >= kNumStrings) return;
    strings_[stringIndex].init(frequencyHz, sampleRate_);
    strings_[stringIndex].trigger(velocity);
}

void StringBank::process(float* out, int n) {
    for (int i = 0; i < n; ++i) out[i] = 0.0f;
    for (auto& s : strings_) s.process(out, n);
}

void StringBank::stopAll() {
    for (auto& s : strings_) s.init(82.41, sampleRate_);
}

}  // namespace myguitar
