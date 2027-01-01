// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_move_speed: the party walks and runs faster on the field, a cheat ([xc3] cheats, move_speed).
//
// The speed of someone on foot comes from their body (controller, slot +0x110): each step of 1/30 s, 0x7100c25a30 takes the top
// speed (+0x30 or +0x34, at most +0x50) times three factors (+0x3c, +0x40, +0x10c) times how far the stick is tilted, and moves the
// speed held at +0x1c0 and +0x1c8 towards it by +0x20 a second, or down by +0x2c. What the character has learned or wears is
// in +0x40 and is worked out anew in every step, so the rate here comes on top of it. For the time of one step the port
// multiplies +0x3c, +0x20 and +0x2c, then puts the game's own numbers back: nothing stays changed.
//
// The states that walk are reached through function tables only, so they are wrapped there, with no lifter site. Only the
// party, and only while no fight is on: the game's own speed counts in battle. Heroes' Vault is all fights. Ladders, vehicles and
// scenes have states of their own and keep their speed. A mod's cheat that does the same turns this one off (xc3_cheat_overlap.h).
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>

#include "nxrt/abi.h"
#include "nxrt/cheats.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"

namespace {
constexpr const char* kTag = "xc3";
constexpr uint64_t kSteps[] = {0x7100c6b760ull, 0x7100c6c190ull, 0x7100c6cdc0ull, 0x7100c5e640ull, 0x7100c6d2b0ull, 0x7100c72b30ull, 0x7100c73240ull};
constexpr int kCount = static_cast<int>(sizeof kSteps / sizeof kSteps[0]);
constexpr uint64_t kController = 0x7100c54010ull;  // (state) -> what moves the character
constexpr uint64_t kMember     = 0x7101a92160ull;  // function table of a party member (as in xc3_leader.cpp); people of the towns have another
constexpr uint64_t kBattle     = 0x7101b27b68ull;  // -> the battle; +0x53c bit 0: a fight is on
constexpr uint32_t kBodySlot = 0x110, kUp = 0x20, kDown = 0x2c, kFactor = 0x3c;

uint64_t g_base = 0;
nxrt::GuestFn g_step[kCount] = {};
std::atomic<float> g_rate{1.0f};

uint64_t at(uint64_t guest) { return g_base + (guest - 0x7100000000ull); }
template <class T> T rd(uint64_t a) { T v; std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), sizeof v); return v; }
void wr(uint64_t a, float v) { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), &v, sizeof v); }

uint64_t call(Ctx* c, uint64_t target, uint64_t a0, uint64_t a1 = 0) {
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    c->x[0] = a0; c->x[1] = a1;
    nxrt::dispatch_call(c, target);
    const uint64_t r = c->x[0];
    std::memcpy(c, &saved, sizeof saved);
    return r;
}

bool fighting() {
    const uint64_t battle = rd<uint64_t>(at(kBattle));
    return battle && (rd<uint8_t>(battle + 0x53c) & 1);
}

// The body of someone of the party whose state this is, else 0: people of the towns and enemies walk in the same states.
uint64_t party_body(Ctx* c, uint64_t state) {
    const uint64_t controller = call(c, at(kController), state);
    const uint64_t who = controller ? rd<uint64_t>(controller + 0x38) : 0;
    if (!who || rd<uint64_t>(who) != at(kMember)) return 0;
    return call(c, rd<uint64_t>(rd<uint64_t>(controller) + kBodySlot), controller, 1);
}

template <int I>
void step(Ctx* c) {
    const float rate = g_rate.load(std::memory_order_relaxed);
    const uint64_t body = rate != 1.0f && !fighting() ? party_body(c, c->x[0]) : 0;
    if (!body) { g_step[I](c); return; }
    const float up = rd<float>(body + kUp), down = rd<float>(body + kDown), factor = rd<float>(body + kFactor);
    wr(body + kUp, up * rate);
    wr(body + kDown, down * rate);
    wr(body + kFactor, factor * rate);
    g_step[I](c);
    // A step that set one of them itself keeps what it set.
    if (rd<float>(body + kUp) == up * rate) wr(body + kUp, up);
    if (rd<float>(body + kDown) == down * rate) wr(body + kDown, down);
    if (rd<float>(body + kFactor) == factor * rate) wr(body + kFactor, factor);
}

template <int... I>
void wrap(std::integer_sequence<int, I...>) { (nxrt::fn_register(at(kSteps[I]), step<I>), ...); }
}  // namespace

void xc3_move_speed_tick() {
    static int64_t next = 0;
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!g_base || now < next) return;
    next = now + 250;
    const bool on = nxrt::config_get_bool("xc3", "cheats", false) && !nxrt::cheats::taken_by_mod("move_speed");
    const double v = on ? nxrt::config_get_double("xc3", "move_speed", 1.0) : 1.0;
    const float rate = std::isfinite(v) ? std::clamp(static_cast<float>(v), 1.0f, 5.0f) : 1.0f;
    if (g_rate.exchange(rate, std::memory_order_relaxed) != rate) NXLOG_I(kTag, "cheats: movement speed x%.2f", rate);
}

void xc3_move_speed_install(uint64_t main_base) {
    for (int i = 0; i < kCount; ++i) {
        g_step[i] = nxrt::fn_lookup(main_base + (kSteps[i] - 0x7100000000ull));
        if (!g_step[i]) {
            NXLOG_W(kTag, "movement speed: no lifted function at 0x%llx, it stays off", static_cast<unsigned long long>(kSteps[i]));
            return;
        }
    }
    g_base = main_base;
    wrap(std::make_integer_sequence<int, kCount>{});
}
