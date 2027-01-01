// SPDX-License-Identifier: GPL-3.0-or-later
// The helper threads that share out large copies (src/gfx/nvn/nvn_copy_crew.h).
#include <cstdint>
#include <cstring>
#include <vector>

#include "nvn_copy_crew.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_copy_crew)

using nxrt::nvn::CopyCrew;

namespace {
// Many ranges of odd lengths: everything in place, nothing beside them touched.
bool copies_exactly(CopyCrew& crew, size_t ranges, size_t unit, uint32_t seed) {
    std::vector<size_t> sizes(ranges);
    size_t all = 0;
    for (size_t i = 0; i < ranges; ++i) all += (sizes[i] = unit + (i * 7919 + seed) % unit) + 64;
    std::vector<uint8_t> src(all), dst(all, 0xEE);
    for (size_t i = 0; i < all; ++i) src[i] = static_cast<uint8_t>((i * 31 + seed) % 237);   // never 0xEE
    size_t at = 0;
    for (size_t n : sizes) { crew.add(dst.data() + at, src.data() + at, n); at += n + 64; }
    crew.run();
    at = 0;
    for (size_t n : sizes) {
        if (std::memcmp(dst.data() + at, src.data() + at, n) != 0) return false;
        for (size_t k = at + n; k < at + n + 64; ++k)
            if (dst[k] != 0xEE) return false;
        at += n + 64;
    }
    return true;
}
}  // namespace

NXTEST(every_byte_arrives_small_and_large) {
    static CopyCrew* const crew = new CopyCrew(3, nullptr);   // its threads live as long as the process
    crew->run();                                              // nothing to do
    for (uint32_t round = 0; round < 200; ++round) CHECK(copies_exactly(*crew, 1 + round % 40, 4096, round));
    for (uint32_t round = 0; round < 40; ++round) CHECK(copies_exactly(*crew, 1 + round % 5, 1500000, round));
}

NXTEST(no_helper_at_all_still_copies) {
    static CopyCrew* const crew = new CopyCrew(0, nullptr);
    CHECK(copies_exactly(*crew, 3, 3000000, 5));
}
