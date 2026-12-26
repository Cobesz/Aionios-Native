// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_nav_line: the line on the ground that leads to an objective jumped sideways for one picture ([xc3] steady_nav_line).
//
// The line is a model whose bones the game places along the route, 2 m apart, 30 times a second. The renderer draws the
// pictures in between as a blend of the last two updates (0x710105e000), bone by bone. When the party has passed the first
// point it is taken off and the others move up by one: bone 5 is then where bone 6 was. The picture in between has every
// point halfway to its neighbour, which cuts the corners of the route and shifts the pattern on it, and the next picture is
// right again. At 30 pictures a second there is no picture in between.
//
// Here such an update is taken as it is. The function is reached through a vtable, so it is wrapped in the function table
// and no lifter site is needed.
#include <atomic>
#include <cstdint>
#include <cstring>

#include "nxrt/abi.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "xc3_nav_line.h"

namespace {
constexpr const char* kTag = "xc3";
constexpr uint64_t kBlend = 0x710105e000ull;   // (older state, out, newer state), s0 = how far from older to newer
constexpr uint64_t kPos = 0x18, kRot = 0x20, kScale = 0x28, kPlaced = 0x30, kBones = 0x44;

nxrt::GuestFn g_orig = nullptr;

template <typename T> T rd(uint64_t at) { T v; std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), sizeof v); return v; }

bool read(uint64_t at, xc3::nav_line::State& s) {
    s.pos = rd<const float*>(at + kPos);
    s.rot = rd<const float*>(at + kRot);
    s.scale = rd<const float*>(at + kScale);
    s.placed = rd<const int16_t*>(at + kPlaced);
    return s.pos && s.rot && s.scale && s.placed;
}

void blend(Ctx* c) {
    const uint64_t older = c->x[0], newer = c->x[2];
    float t;
    std::memcpy(&t, &c->v[0], sizeof t);
    const uint32_t bones = rd<uint32_t>(older + kBones);
    if (t > 0.0f && t < 1.0f && bones && bones <= xc3::nav_line::kMost && bones == rd<uint32_t>(newer + kBones)) {
        xc3::nav_line::State a, b;
        if (read(older, a) && read(newer, b) && xc3::nav_line::other_points(a, b, static_cast<int>(bones))) {
            const float one = 1.0f;
            std::memcpy(&c->v[0], &one, sizeof one);
            static std::atomic<bool> said{false};
            if (!said.exchange(true)) NXLOG_I(kTag, "navigation line: an update with other points is not blended (%u bones)", bones);
        }
    }
    g_orig(c);
}
}  // namespace

void xc3_nav_line_install(uint64_t main_base) {
    if (!nxrt::config_get_bool("xc3", "steady_nav_line", true)) {
        NXLOG_I(kTag, "navigation line: left to the game ([xc3] steady_nav_line = false)");
        return;
    }
    const uint64_t at = main_base + (kBlend - 0x7100000000ull);
    g_orig = nxrt::fn_lookup(at);
    if (!g_orig) { NXLOG_W(kTag, "navigation line: no lifted function at 0x%llx, left to the game", static_cast<unsigned long long>(at)); return; }
    nxrt::fn_register(at, blend);
}
