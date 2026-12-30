// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace nxrt::nvn::be::gpu {

// Slot 0 scales the target. Fragment textures and images come before vertex textures.
// Keep the signed values: a negative scale also enables subpixel fetch offsets.
struct SupportScales {
    int frag_count = 0;
    uint64_t low = 0;
    uint32_t high = 0;
    std::array<uint32_t, 73> bits{};

    void set(int slot, float scale) {
        bits[slot] = std::bit_cast<uint32_t>(scale);
        if (slot < 64) low |= uint64_t{1} << slot;
        else high |= 1u << (slot - 64);
    }

    template<class Fn>
    void for_each_slot(Fn visit) const {
        for (auto mask = low; mask; mask &= mask - 1) visit(std::countr_zero(mask));
        for (auto mask = high; mask; mask &= mask - 1) visit(64 + std::countr_zero(mask));
    }

    bool operator==(const SupportScales&) const = default;
};

struct SupportScaleHash {
    size_t operator()(const SupportScales& key) const noexcept {
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
        mix(key.frag_count);
        mix(key.low);
        mix(key.high);
        key.for_each_slot([&](int i) { mix(key.bits[i]); });
        return static_cast<size_t>(h);
    }
};

// A hash alone cannot identify the contents of a support buffer (#91). Both
// lookup paths check equality. Map entries stay at stable addresses until clear.
template<class Alloc, class Hash = SupportScaleHash>
class SupportScaleCache {
    using Map = std::unordered_map<SupportScales, Alloc, Hash>;
    Map entries;
    const typename Map::value_type* last = nullptr;

public:
    SupportScaleCache() = default;
    SupportScaleCache(const SupportScaleCache&) = delete;
    SupportScaleCache& operator=(const SupportScaleCache&) = delete;

    const Alloc* find(const SupportScales& key) {
        if (last && last->first == key) return &last->second;
        auto it = entries.find(key);
        if (it == entries.end()) return nullptr;
        last = &*it;
        return &last->second;
    }

    void insert(const SupportScales& key, const Alloc& alloc) {
        last = &*entries.emplace(key, alloc).first;
    }

    void clear() {
        last = nullptr;
        entries.clear();
    }
};

}  // namespace nxrt::nvn::be::gpu
