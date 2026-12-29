// SPDX-License-Identifier: GPL-3.0-or-later
// The renderer's FIFO throttling detector (src/gfx/fifo_throttle.h): a native Wayland FIFO swapchain capped at ~20 fps
// must switch away, while a healthy display-paced FIFO or a legitimately slow frame with little swapchain wait must not.
#include "../src/gfx/fifo_throttle.h"
#include "test_framework.h"

NXTEST_GROUP(fifo_throttle)

using nxrt::gfx::FifoThrottleDetector;

NXTEST(detects_the_20fps_wayland_fifo_throttle) {
    FifoThrottleDetector d;
    for (int i = 0; i < 19; ++i) {
        CHECK(!d.sample(50.0, 44.0));   // 19 * 50 ms < the first 1 s window
        CHECK(!d.triggered());
    }
    CHECK(!d.sample(50.0, 44.0));       // first window: 19.8 fps with 88% of the frame in acquire/present, needs a second window
    CHECK_EQ(d.throttled_windows(), 1u);
    for (int i = 0; i < 19; ++i) {
        CHECK(!d.sample(50.0, 44.0));   // second window still filling
        CHECK(!d.triggered());
    }
    CHECK(d.sample(50.0, 44.0));        // second consecutive throttled window
    CHECK(d.triggered());
    CHECK(d.sample(50.0, 44.0));        // latched until reset()
    d.reset();
    CHECK(!d.triggered());
    CHECK_EQ(d.throttled_windows(), 0u);
    CHECK(!d.sample(50.0, 44.0));
}

NXTEST(keeps_healthy_fifo_pacing) {
    FifoThrottleDetector high_refresh, sixty_hz, thirty_fps_cap;
    for (int i = 0; i < 600; ++i) {
        CHECK(!high_refresh.sample(4.17, 2.0));    // 240 Hz
        CHECK(!sixty_hz.sample(16.7, 10.0));       // 60 Hz
        CHECK(!thirty_fps_cap.sample(33.3, 20.0)); // 30 fps cap
    }
    CHECK(!high_refresh.triggered());
    CHECK(!sixty_hz.triggered());
    CHECK(!thirty_fps_cap.triggered());
}

NXTEST(keeps_slow_frames_that_do_not_wait_on_the_swapchain) {
    FifoThrottleDetector cpu_bound, partly_gpu_bound;
    for (int i = 0; i < 120; ++i) {
        CHECK(!cpu_bound.sample(60.0, 5.0));       // 16.7 fps from CPU work: 8% in the swapchain
        CHECK(!partly_gpu_bound.sample(50.0, 25.0));   // 50% in the swapchain: not the ~20 fps FIFO cap
    }
    CHECK(!cpu_bound.triggered());
    CHECK(!partly_gpu_bound.triggered());
}

NXTEST(a_transient_hitch_does_not_trigger) {
    FifoThrottleDetector d;
    for (int i = 0; i < 30; ++i) {
        const double interval = i == 10 ? 200.0 : 16.7;   // one stalled frame in a healthy 60 fps run
        const double wait = i == 10 ? 50.0 : 10.0;
        CHECK(!d.sample(interval, wait));
    }
    CHECK(!d.triggered());
}

// A single prolonged compositor stall (for example 1.1 s) can dominate one window's averages, but it is one slow
// frame among otherwise healthy 60 fps frames and must not trigger the fallback at any position in the window.
NXTEST(single_prolonged_stall_during_healthy_presentation_does_not_trigger) {
    for (int stall_at : {0, 5, 12, 25, 40, 60, 100}) {
        FifoThrottleDetector d;
        for (int i = 0; i < 180; ++i) {
            const bool stall = i == stall_at;
            const double interval = stall ? 1100.0 : 16.7;
            const double wait = stall ? 1000.0 : 10.0;
            CHECK_MSG(!d.sample(interval, wait), std::string("stall_at=") + std::to_string(stall_at) + " i=" + std::to_string(i));
            CHECK(!d.triggered());
        }
        CHECK_EQ(d.throttled_windows(), 0u);
    }
}

// One throttled window followed by a healthy window resets the streak; the following two throttled windows trigger.
NXTEST(throttling_must_be_sustained_across_consecutive_windows) {
    FifoThrottleDetector d;
    for (int i = 0; i < 20; ++i) CHECK(!d.sample(50.0, 44.0));   // window 1 throttled
    CHECK_EQ(d.throttled_windows(), 1u);
    for (int i = 0; i < 60; ++i) CHECK(!d.sample(16.7, 10.0));   // healthy window resets the streak
    CHECK_EQ(d.throttled_windows(), 0u);
    for (int i = 0; i < 19; ++i) CHECK(!d.sample(50.0, 44.0));  // window 3 throttled (streak 1)
    CHECK(!d.sample(50.0, 44.0));
    CHECK(!d.triggered());
    CHECK_EQ(d.throttled_windows(), 1u);
    for (int i = 0; i < 19; ++i) CHECK(!d.sample(50.0, 44.0));  // window 4 throttled (streak 2)
    CHECK(d.sample(50.0, 44.0));
    CHECK(d.triggered());
}
