// SPDX-License-Identifier: GPL-3.0-or-later
// Build as C++20 with xc3/src and third_party/fefw-recomp/recomp/include on the include path.
#include "xc3_grass_cells.h"
#include <cassert>
#include <bit>
#include <limits>
#include <initializer_list>

static unsigned calls;
static void sine(Ctx *__restrict c) {
    ++calls;
    vlow32(&c->v[0], c->v[0].w[0] ^ 123u);
}
static void cosine(Ctx *__restrict c) {
    ++calls;
    vlow32(&c->v[0], c->v[0].w[0] ^ 456u);
}
static void sets_status(Ctx *__restrict c) {
    sine(c);
    ++c->fpsr;
}

int main() {
    Ctx c{};
    auto eval = [&](float angle, bool cos = false) {
        vlow32f(&c.v[0], angle);
        if (cos) xc3_grass_trig<true>(&c, cosine);
        else xc3_grass_trig<false>(&c, sine);
        assert(c.v[0].w[0] == (std::bit_cast<uint32_t>(angle) ^ (cos ? 456u : 123u)));
    };
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < 256; ++i) {
            const float angle = float(i) * 0.024543693f;
            eval(angle);
            eval(angle, true);
        }
        assert(calls == 512);
    }
    eval(-0.0f);
    eval(0.0f);
    eval(0.001f);
    eval(0.0f);
    assert(calls == 516); // all share slot zero
    ++c.fpcr;
    eval(0.0f);
    eval(0.0f);
    assert(calls == 517);
    for (unsigned pass = 0; pass < 2; ++pass) {
        eval(-1.0f);
        eval(8.0f);
        eval(std::numeric_limits<float>::infinity());
        eval(std::numeric_limits<float>::quiet_NaN());
        vlow32f(&c.v[0], 7.5f);
        xc3_grass_trig<false>(&c, sets_status);
    }
    assert(calls == 527 && c.fpsr == 2);

    // Empty, truncated, nested and shorter walks never modify the cells.
    uint64_t cells[64]{};
    for (unsigned length : {0u, 40000u, 65u, 1u}) {
        Xc3GrassPrefetch walk;
        for (unsigned i = 0; i < length; ++i) {
            walk.visit(reinterpret_cast<uintptr_t>(&cells[i % 56]));
            if (i == 32) {
                Xc3GrassPrefetch nested;
                nested.visit(reinterpret_cast<uintptr_t>(cells));
            }
        }
    }
    for (auto value : cells) assert(value == 0);
}
