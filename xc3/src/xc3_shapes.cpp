// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_shapes: no step for a collision shape that is still being put together ([xc3] finished_shapes_only).
//
// A shape made of several parts (0x360 bytes, made by 0x71011134f0 when an enemy or an object needs one) is put into
// the physics' list first and filled afterwards: 0x710111f820 writes the number of parts, then allocates the parts and
// their matrices, fills them in, runs the shape's step itself and sets bit 0x800 of its state last. The physics thread
// walks that list without a lock meanwhile. When it reaches a shape between those two moments it follows pointers that
// are not there yet, and the game crashes (issue #95: twice on one PC). The game normally waits for the physics before it
// makes a shape; what let the two meet there is not known.
//
// The step is left out for such a shape. Nothing is lost: the thread that fills it runs the step itself, and the next
// walk takes it as usual. A shape with no parts never gets that bit and always goes on to the game's own code.
//
// The step is reached through a table, so it is wrapped and no lifter site is needed.
#include <atomic>
#include <cstdint>

#include "nxrt/abi.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"

namespace {
constexpr const char* kTag = "xc3";
constexpr uint64_t kStep = 0x7101120d30ull;   // (shape): its bounds and its parts' places for this step
constexpr uint32_t kState = 0x1c, kFinished = 0x800, kParts = 0x32c;

nxrt::GuestFn g_step = nullptr;
std::atomic<uint32_t> g_left_out{0};

uint32_t word(uint64_t a) {
    return reinterpret_cast<const std::atomic<uint32_t>*>(static_cast<uintptr_t>(a))->load(std::memory_order_acquire);
}

void step(Ctx* c) {
    const uint64_t shape = c->x[0];
    if (word(shape + kParts) != 0 && !(word(shape + kState) & kFinished)) {
        const uint32_t n = g_left_out.fetch_add(1, std::memory_order_relaxed) + 1;
        if (n <= 5 || n % 1000 == 0)
            NXLOG_I(kTag, "shapes: the physics met one that was still being made, left out this step (%u so far)", n);
        return;
    }
    g_step(c);
}
}  // namespace

void xc3_shapes_install(uint64_t main_base) {
    if (!nxrt::config_get_bool("xc3", "finished_shapes_only", true)) return;
    const uint64_t at = main_base + (kStep - 0x7100000000ull);
    g_step = nxrt::fn_lookup(at);
    if (!g_step) {
        NXLOG_W(kTag, "shapes: the collision step is not where it was expected, left as it is");
        return;
    }
    nxrt::fn_register(at, step);
}
