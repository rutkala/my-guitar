// IR convolution (cabinet). Direct FIR — fine for short IRs in the
// host test and as a fallback; on Android the cab is GxUltraCab (LV2),
// which does its own convolution. Do not use this on the real-time
// audio thread with a long IR without partitioning it first.
#pragma once

#include <vector>

namespace myguitar {

class Convolver {
public:
    void setIr(const std::vector<float>& ir);  // copies the IR
    void reset();
    // In-place, n samples. No allocation.
    void process(float* data, int n);
    bool hasIr() const { return !ir_.empty(); }
    int irLength() const { return static_cast<int>(ir_.size()); }

private:
    std::vector<float> ir_;
    std::vector<float> history_;
    std::size_t writePos_ = 0;
};

}  // namespace myguitar
