// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace nxrt::nvn::be::gpu {

// Count long waits for work already submitted. Single hitches and waits
// behind CPU recording do not justify profiling the next submissions.
struct SlowGpuWindow {
    uint64_t first_ms = 0;
    unsigned count = 0;
    bool observe(uint64_t now_ms, uint64_t wait_us) {
        if (wait_us < 20000) return false;
        if (!count || now_ms - first_ms > 1000) {
            first_ms = now_ms;
            count = 0;
        }
        if (++count < 8) return false;
        count = 0;
        return true;
    }
};

}  // namespace nxrt::nvn::be::gpu
