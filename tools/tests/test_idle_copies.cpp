// SPDX-License-Identifier: GPL-3.0-or-later
#include "nvn_idle_copies.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>

using namespace nxrt::nvn;

int main() {
    // An 8 GB card: 512 MiB are to stay free.
    assert(vram_short_mb(4000, 7000, 8192) == 0);
    assert(vram_short_mb(6400, 7000, 8192) == 0 && vram_short_mb(6600, 7000, 8192) == 112);
    assert(vram_short_mb(5796, 5796, 8192) == 512);    // a driver that calls what is held the limit
    assert(vram_short_mb(6000, 5000, 8192) == 1512);
    assert(vram_short_mb(6000, 0, 8192) == 0);         // no figure from the driver
    assert(vram_short_mb(6400, 15227, 15995) == 0);

    constexpr uint64_t kMiB = 1ull << 20;
    const std::vector<IdleCopy> all = {{0, 0, 160 * kMiB, 0, false}, {0, 1, 160 * kMiB, 12, false}, {1, 0, 32 * kMiB, 90, true},
                                       {1, 1, 160 * kMiB, 40, false}, {2, 0, 8 * kMiB, 9, false}, {2, 1, 0, 99, false}};
    auto go = pick_idle_copies(all, 100 * kMiB);
    assert(go.size() == 1 && go[0].mirror == 1 && go[0].chunk == 1);    // the longest idle one, and no more than needed
    go = pick_idle_copies(all, 4096 * kMiB);
    assert(go.size() == 2 && go[1].mirror == 0 && go[1].chunk == 1);    // never one in use, nor the card's own results
    assert(pick_idle_copies(all, 0).empty() && pick_idle_copies({}, kMiB).empty());
    std::printf("idle copies: PASS\n");
    return 0;
}
