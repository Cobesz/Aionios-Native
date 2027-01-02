// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] trim_idle_copies: which parts of the pool copies are given back when the card runs out of video memory. Pure, so the tests can call it.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nxrt::nvn {

constexpr uint32_t kIdleCopySeconds = 10;
constexpr uint32_t kPressureIdleSeconds = 5;

// A rapid return under a full budget can undo a whole trim in a few draws.
// Bound the PCIe tradeoff to two full size copies. Never split a binding.
constexpr uint64_t kReturnLimit = 320ull << 20;
inline bool small_radeon(uint32_t vendor, bool discrete, uint64_t vram) {
    return vendor == 0x1002 && discrete && vram && vram <= (8ull << 30);
}

inline bool try_nonlocal_return(bool pressure, uint32_t age, uint64_t bytes, uint64_t live) {
    // Leave small tails local so they cannot crowd out a full chunk.
    return pressure && age <= kIdleCopySeconds && bytes >= (128ull << 20) &&
           bytes <= kReturnLimit && live <= kReturnLimit - bytes;
}

struct IdleCopy {
    size_t mirror = 0, chunk = 0;
    uint64_t bytes = 0;
    uint32_t idle_s = 0;       // seconds since the last binding
    bool only_copy = false;    // it may hold results of the card that are nowhere else
};

inline uint64_t vram_reserve_mb(uint64_t total_mb) {
    return std::clamp<uint64_t>(total_mb / 16, 256, 1024);
}

// Travel can add hundreds of MiB between samples. Watch more closely
// within two reserves of the limit, before we actually need to trim.
inline bool vram_near_limit(uint64_t used_mb, uint64_t allowed_mb, uint64_t total_mb) {
    return allowed_mb && used_mb + 2 * vram_reserve_mb(total_mb) >= allowed_mb;
}

// How many MiB are missing until `reserve` is free. A driver that reports exactly what is held as the limit is full too.
inline uint64_t vram_short_mb(uint64_t used_mb, uint64_t allowed_mb, uint64_t total_mb) {
    if (!allowed_mb) return 0;
    const uint64_t reserve = vram_reserve_mb(total_mb);
    return used_mb + reserve > allowed_mb ? used_mb + reserve - allowed_mb : 0;
}

// Under VRAM pressure the device-local copies stop competing with the render targets and FSR contexts for the card:
// the copy budget is capped at 512 MiB and further chunks go to host memory. Seen on an 8 GiB RX 7600 (NAVI33) with
// 4K FSR: 1.5 GiB of copies plus old+new scaled render targets crossed the budget on a live quality/model switch, the
// GPU spilled to shared memory and the machine locked up.
constexpr uint64_t kPressureCopyCap = 512ull << 20;
inline uint64_t effective_mirror_cap(uint64_t normal_cap, bool pressure) {
    return pressure ? std::min(normal_cap, kPressureCopyCap) : normal_cap;
}
inline bool vram_pressure_needed(uint64_t used_mb, uint64_t allowed_mb, uint64_t total_mb) {
    return vram_short_mb(used_mb, allowed_mb, total_mb) > 0;
}

// The parts to give back for `need` bytes, longest idle first; fewer when there are no more.
inline std::vector<IdleCopy> pick_idle_copies(std::vector<IdleCopy> all, uint64_t need, bool pressure = false) {
    const uint32_t age = pressure ? kPressureIdleSeconds : kIdleCopySeconds;
    all.erase(std::remove_if(all.begin(), all.end(), [age](const IdleCopy& c) { return c.only_copy || !c.bytes || c.idle_s < age; }), all.end());
    std::stable_sort(all.begin(), all.end(), [](const IdleCopy& a, const IdleCopy& b) { return a.idle_s > b.idle_s; });
    size_t n = 0;
    for (uint64_t got = 0; n < all.size() && got < need; ++n) got += all[n].bytes;
    all.resize(n);
    return all;
}

}  // namespace nxrt::nvn
