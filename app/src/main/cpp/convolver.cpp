// IR convolution — direct FIR, short IRs only (see header warning).
#include "convolver.h"

#include <algorithm>

namespace myguitar {

void Convolver::setIr(const std::vector<float>& ir) {
    ir_ = ir;
    history_.assign(ir_.size() + 4096, 0.0f);
    writePos_ = 0;
}

void Convolver::reset() {
    std::fill(history_.begin(), history_.end(), 0.0f);
    writePos_ = 0;
}

void Convolver::process(float* data, int n) {
    if (ir_.empty()) return;
    const std::size_t hlen = history_.size();
    for (int i = 0; i < n; ++i) {
        history_[writePos_] = data[i];
        float acc = 0.0f;
        const std::size_t m = std::min(ir_.size(), hlen);
        for (std::size_t k = 0; k < m; ++k) {
            const std::size_t idx =
                (writePos_ + hlen - k) % hlen;
            acc += ir_[k] * history_[idx];
        }
        data[i] = acc;
        writePos_ = (writePos_ + 1) % hlen;
    }
}

}  // namespace myguitar
