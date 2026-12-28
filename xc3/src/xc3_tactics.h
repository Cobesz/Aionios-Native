// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace xc3::tactics {
constexpr uint8_t kFocus = 1, kFollow = 2, kCycle = 4, kFusion = 8;
constexpr uint8_t kToggles = kFocus | kFollow | kFusion;

struct Orders {
    uint8_t flags = 0, combo = 0;
    int encode() const { return flags | (combo << 4); }
    static Orders decode(int64_t value) {
        if (value < 0 || value > 0x2b || (value & kCycle)) return {};
        return {static_cast<uint8_t>(value & kToggles), static_cast<uint8_t>(value >> 4)};
    }

    // Keep only the choices the player touched. Bit 2 cycles a separate selector.
    void accept(uint8_t pressed, uint8_t result, uint8_t choice, bool fr) {
        const auto mask = pressed & kToggles;
        flags = (flags & ~mask) | (result & mask);
        if (!fr && (pressed & kCycle) && choice <= 2) combo = choice;
    }
    void apply(uint8_t& active, uint8_t& choice, bool fr, bool fusion_locked) const {
        active |= flags & (fusion_locked ? kFocus | kFollow : kToggles);
        if (!fr && !choice) choice = combo;
    }
};

inline int pair_for(uint32_t dpad) {
    return dpad == 0x1000 ? 0 : dpad == 0x4000 ? 1 : dpad == 0x8000 ? 2 : -1;
}
}  // namespace xc3::tactics

struct Ctx;

bool xc3_hero_fighter(Ctx* c, uint64_t fighter);
bool xc3_change_leader(Ctx* c, uint64_t battle, uint64_t from, uint32_t target, bool form);
bool xc3_hero_tactics();
uint32_t xc3_hero_pairs();
void xc3_tactics_end_tick(bool weapon_out);
void xc3_tactics_install(uint64_t base);
