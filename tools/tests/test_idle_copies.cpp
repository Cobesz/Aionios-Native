// SPDX-License-Identifier: GPL-3.0-or-later
#include "nvn_idle_copies.h"
#include "nvn_slow_gpu.h"
#include "../extras/ffx_cache.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>

using namespace nxrt::nvn;

int main() {
    be::gpu::SlowGpuWindow waits;
    for (unsigned i = 0; i < 100; ++i) assert(!waits.observe(i, 19999));
    assert(!waits.observe(200, 250000)); // a single hitch expires
    for (unsigned i = 0; i < 7; ++i) assert(!waits.observe(1201 + i * 100, 20000));
    assert(waits.observe(2201, 20000));
    assert(!waits.observe(2300, 30000)); // trigger resets the count

    // An 8 GB card: 512 MiB are to stay free.
    assert(vram_short_mb(4000, 7000, 8192) == 0);
    assert(vram_short_mb(6400, 7000, 8192) == 0 && vram_short_mb(6600, 7000, 8192) == 112);
    assert(vram_short_mb(5796, 5796, 8192) == 512);    // a driver that calls what is held the limit
    assert(vram_short_mb(6000, 5000, 8192) == 1512);
    assert(vram_short_mb(6000, 0, 8192) == 0);         // no figure from the driver
    assert(vram_short_mb(6400, 15227, 15995) == 0);
    assert(!vram_near_limit(5975, 7000, 8192));
    assert(vram_near_limit(5976, 7000, 8192));
    assert(!vram_near_limit(7000, 0, 8192));
    assert(vram_near_limit(7000, 7000, 8192));

    constexpr uint64_t kMiB = 1ull << 20;
    assert(small_radeon(0x1002, true, 8192 * kMiB));
    assert(!small_radeon(0x1002, false, 8192 * kMiB));
    assert(!small_radeon(0x10de, true, 8192 * kMiB));
    assert(!small_radeon(0x1002, true, 0));
    assert(!small_radeon(0x1002, true, 8193 * kMiB));
    constexpr uint64_t chunk = 160 * kMiB;
    assert(try_nonlocal_return(true, 0, chunk, 0));
    assert(try_nonlocal_return(true, 10, chunk, chunk));
    assert(!try_nonlocal_return(true, 11, chunk, 0));
    assert(!try_nonlocal_return(false, 1, chunk, 0));
    assert(!try_nonlocal_return(true, 1, 60 * kMiB, 0));
    assert(!try_nonlocal_return(true, 1, chunk, chunk + 1));
    assert(!try_nonlocal_return(true, 1, chunk, 2 * chunk));
    assert(!try_nonlocal_return(true, 1, UINT64_MAX, 0));

    const std::vector<IdleCopy> all = {{0, 0, 160 * kMiB, 0, false}, {0, 1, 160 * kMiB, 12, false}, {1, 0, 32 * kMiB, 90, true},
                                       {1, 1, 160 * kMiB, 40, false}, {2, 0, 8 * kMiB, 4, false}, {2, 1, 0, 99, false}};
    auto go = pick_idle_copies(all, 100 * kMiB);
    assert(go.size() == 1 && go[0].mirror == 1 && go[0].chunk == 1);    // the longest idle one, and no more than needed
    go = pick_idle_copies(all, 4096 * kMiB);
    assert(go.size() == 2 && go[1].mirror == 0 && go[1].chunk == 1);    // never one in use, nor the card's own results
    assert(pick_idle_copies(all, 0).empty() && pick_idle_copies({}, kMiB).empty());
    assert(pick_idle_copies({{0, 0, kMiB, 9, false}}, kMiB).empty());
    assert(pick_idle_copies({{0, 0, kMiB, 4, false}}, kMiB, true).empty());
    assert(pick_idle_copies({{0, 0, kMiB, 5, false}}, kMiB, true).size() == 1);
    assert(pick_idle_copies({{0, 0, kMiB, 5, true}}, kMiB, true).empty());

    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    struct Slot { int ctx; Clock::time_point used; };
    const auto now = Clock::now();
    std::vector<Slot> sizes;
    using nxrt::extras::take_idle_ffx;
    assert(!take_idle_ffx(sizes, now));
    sizes = {{1, now - 59s}, {2, now}, {3, now - 60s}, {4, now - 47s}, {5, now - 28s}};
    assert(take_idle_ffx(sizes, now) == 3 && sizes.size() == 4);
    assert(!take_idle_ffx(sizes, now));
    assert(take_idle_ffx(sizes, now + 60s) == 1);
    assert(!take_idle_ffx(sizes, now + 60s) && sizes.size() == 3 && sizes.front().ctx == 2);
    sizes = {{4, now}, {5, now}, {6, now}, {7, now}};
    assert(!take_idle_ffx(sizes, now + 60s));  // tied, no clear victim
    std::printf("idle copies: PASS\n");
    return 0;
}
