// SPDX-License-Identifier: GPL-3.0-or-later
// FIFO present throttling detector for the renderer's swapchain (vk_renderer.cpp).
//
// Some Wayland compositors pace native Wayland FIFO swapchains far below their refresh rate (KDE/KWin on Bazzite was
// seen at 20 fps on a 240 Hz display even for vkcube, while immediate and mailbox ran unpaced). When a FIFO swapchain
// spends most of each slow frame waiting in acquire/present, the renderer switches the session to mailbox or immediate
// instead of leaving the game stuck at that rate.
#pragma once

#include <cstdint>

namespace nxrt::gfx {

class FifoThrottleDetector {
public:
    static constexpr int kMinSamples = 12;
    static constexpr double kMinWindowMs = 1000.0;
    static constexpr double kSlowIntervalMs = 40.0;     // 25 fps or slower
    static constexpr double kMinWaitMs = 30.0;
    static constexpr double kMinWaitFraction = 0.65;

    // A presented frame: interval_ms since the previous one and wait_ms spent inside vkAcquireNextImageKHR plus
    // vkQueuePresentKHR. Returns true once the current window is throttled; latches until reset().
    bool sample(double interval_ms, double wait_ms) {
        if (triggered_) return true;
        if (!(interval_ms > 0.0)) return false;
        sum_interval_ += interval_ms;
        sum_wait_ += wait_ms > 0.0 ? wait_ms : 0.0;
        ++samples_;
        if (samples_ < kMinSamples || sum_interval_ < kMinWindowMs) return false;
        const double interval = mean_interval_ms();
        const double wait = mean_wait_ms();
        if (interval >= kSlowIntervalMs && wait >= kMinWaitMs && wait >= kMinWaitFraction * interval) {
            triggered_ = true;
            return true;
        }
        samples_ = 0;
        sum_interval_ = 0.0;
        sum_wait_ = 0.0;
        return false;
    }

    void reset() {
        triggered_ = false;
        samples_ = 0;
        sum_interval_ = 0.0;
        sum_wait_ = 0.0;
    }
    bool triggered() const { return triggered_; }
    double mean_interval_ms() const { return samples_ ? sum_interval_ / static_cast<double>(samples_) : 0.0; }
    double mean_wait_ms() const { return samples_ ? sum_wait_ / static_cast<double>(samples_) : 0.0; }
    std::uint32_t samples() const { return samples_; }

private:
    std::uint32_t samples_ = 0;
    double sum_interval_ = 0.0;
    double sum_wait_ = 0.0;
    bool triggered_ = false;
};

}  // namespace nxrt::gfx
