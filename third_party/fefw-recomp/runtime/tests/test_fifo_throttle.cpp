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
        CHECK(!d.sample(50.0, 44.0));   // 19 * 50 ms < the 1 s window
        CHECK(!d.triggered());
    }
    CHECK(d.sample(50.0, 44.0));        // 20 * 50 ms = 1 s: 19.8 fps with 88% of the frame in acquire/present
    CHECK(d.triggered());
    CHECK(d.sample(50.0, 44.0));        // latched until reset()
    d.reset();
    CHECK(!d.triggered());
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
