// Karplus-Strong plucked string — the DRY source only.
// It is the string, not the amp. The amp/cab come from LV2 plugins
// (GxBlueAmp / GxUltraCab) via lv2_host; this file must not grow an
// "electric" waveshaper. Keep it clean, keep it the string.
#pragma once

#include <cstddef>
#include <vector>

namespace myguitar {

// One plucked string. Sample-rate independent; call trigger() to pluck.
class PluckedString {
public:
    static constexpr double kMinFrequencyHz = 20.0;

    PluckedString() = default;

    // Allocates ring buffer capacity once for down to kMinFrequencyHz.
    // Safe to call off the audio thread or when sample rate changes.
    void init(double frequencyHz, int sampleRate);
    // Re-tune without allocating (audio-thread safe after init()).
    void setFrequency(double frequencyHz, int sampleRate);
    // Pluck with velocity (clamped to [0, kMaxPluckVelocity]).
    void trigger(float velocity = 1.0f);
    // Render n samples, adding into out (out is NOT cleared).
    void process(float* out, int n);
    bool isActive() const { return active_; }

    // Step 2 pluck cap: keep dry excitation peak <= 0.2 before the amp.
    static constexpr float kMaxPluckVelocity = 0.2f;

private:
    std::vector<float> ring_;
    std::size_t len_ = 0;
    std::size_t pos_ = 0;
    float decay_ = 0.996f;  // per-sample loop gain; natural decay.
    float blend_ = 0.5f;    // Karplus-Strong averaging factor.
    bool active_ = false;
    // Deterministic pseudo-random excitation (no rand() on audio thread).
    unsigned int seed_ = 0x1234567u;
};

// Voice pool: 6 strings, polyphonic, re-pluck replaces the previous note
// on the same string (MOD-SOUND-001 Gherkin behaviour).
class StringBank {
public:
    static constexpr int kNumStrings = 6;
    void init(int sampleRate);
    // stringIndex 0..5, frequency in Hz.
    void pluck(int stringIndex, double frequencyHz, float velocity = 1.0f);
    void process(float* out, int n);  // out is cleared, then filled.
    void stopAll();

private:
    PluckedString strings_[kNumStrings];
    int sampleRate_ = 48000;
};

}  // namespace myguitar
