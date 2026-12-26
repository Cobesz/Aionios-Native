// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] trim_idle_copies: which parts of the pool copies are given back when the card runs out of video memory. Pure, so the tests can call it.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nxrt::nvn {

constexpr uint32_t kIdleCopySeconds = 10;    // a part no draw has bound for this long is idle

struct IdleCopy {
    size_t mirror = 0, chunk = 0;
    uint64_t bytes = 0;
    uint32_t idle_s = 0;       // seconds since the last binding
    bool only_copy = false;    // it may hold results of the card that are nowhere else
};

// How many MiB are missing until `reserve` is free. A driver that reports exactly what is held as the limit is full too.
inline uint64_t vram_short_mb(uint64_t used_mb, uint64_t allowed_mb, uint64_t total_mb) {
    if (!allowed_mb) return 0;
    const uint64_t reserve = std::clamp<uint64_t>(total_mb / 16, 256, 1024);
    return used_mb + reserve > allowed_mb ? used_mb + reserve - allowed_mb : 0;
}

// The parts to give back for `need` bytes, longest idle first; fewer when there are no more.
inline std::vector<IdleCopy> pick_idle_copies(std::vector<IdleCopy> all, uint64_t need) {
    all.erase(std::remove_if(all.begin(), all.end(), [](const IdleCopy& c) { return c.only_copy || !c.bytes || c.idle_s < kIdleCopySeconds; }), all.end());
    std::stable_sort(all.begin(), all.end(), [](const IdleCopy& a, const IdleCopy& b) { return a.idle_s > b.idle_s; });
    size_t n = 0;
    for (uint64_t got = 0; n < all.size() && got < need; ++n) got += all[n].bytes;
    all.resize(n);
    return all;
}

}  // namespace nxrt::nvn
