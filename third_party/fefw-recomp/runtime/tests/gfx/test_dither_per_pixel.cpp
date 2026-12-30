// SPDX-License-Identifier: GPL-3.0-or-later
// nxrt::nvn::dither_per_pixel (nvn_spirv_dither.h): against a shader written for this test, and against the shader cache of Xenoblade
// Chronicles 3. That cache is game-derived data: it is read at run time from the folder in NXTEST_XC3_SPIRV (a cache's spirv folder) and
// never copied into the repository. The case that needs it skips when it is not set.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "test_framework.h"

#include "dither_per_pixel_spirv.inc"
#include "effect_fade_spirv.inc"
#include "nvn/nvn_shaders.h"
#include "nvn/nvn_spirv_dither.h"

NXTEST_GROUP(dither_per_pixel)

namespace {

namespace fs = std::filesystem;
const char* kSpirvVal = "C:\\VulkanSDK\\1.4.363.0\\Bin\\spirv-val.exe";

std::vector<uint32_t> test_shader() { return {std::begin(kDitherSpv), std::end(kDitherSpv)}; }

int count_op(const std::vector<uint32_t>& w, uint32_t op) {
    int n = 0;
    for (size_t i = 5; i < w.size() && (w[i] >> 16); i += w[i] >> 16) n += (w[i] & 0xffffu) == op;
    return n;
}

// True, or spirv-val is not on this machine.
bool valid(const std::vector<uint32_t>& w) {
    std::error_code ec;
    if (!fs::is_regular_file(kSpirvVal, ec)) return true;
    const char* temp = std::getenv("TEMP");
    const fs::path tmp = fs::path(temp ? temp : ".") / "nxrt_dither.spv";
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
    }
    const std::string cmd = std::string("\"\"") + kSpirvVal + "\" --target-env vulkan1.3 \"" + tmp.string() + "\"\"";
    const bool ok = std::system(cmd.c_str()) == 0;
    fs::remove(tmp, ec);
    return ok;
}

bool support_buffer_used(const std::vector<uint32_t>& w) {
    nxrt::nvn::be::ShaderReflection r;
    if (!nxrt::nvn::be::reflect_spirv(w.data(), w.size(), r)) return false;
    for (const auto& b : r.bindings)
        if (b.nvn.source == nxrt::nvn::be::NvnSource::SupportBuffer) return b.used;
    return false;
}

}  // namespace

NXTEST(both_axes_follow_the_render_scale) {
    const std::vector<uint32_t> in = test_shader();
    std::vector<uint32_t> w = in;
    CHECK(!support_buffer_used(in));
    REQUIRE(nxrt::nvn::dither_per_pixel(w));
    CHECK_EQ(count_op(w, 133), count_op(in, 133) + 2);   // one more OpFMul for .x and one for .y; .z and .w stay
    CHECK_EQ(count_op(w, 65), count_op(in, 65) + 2);     // render_scale[0] read twice
    CHECK(support_buffer_used(w));
    CHECK(valid(w));
}

// A shader without the discard, or one whose products are no pattern position, uses that uniform for something else.
NXTEST(leaves_other_shaders_alone) {
    std::vector<uint32_t> no_discard = test_shader(), no_floor = test_shader();
    for (size_t i = 5; i < no_discard.size(); i += no_discard[i] >> 16) {
        if ((no_discard[i] & 0xffffu) == 252) no_discard[i] = (1u << 16) | 253u;                                    // OpKill -> OpReturn
        if ((no_floor[i] & 0xffffu) == 12 && no_floor[i + 4] == 8) no_floor[i + 4] = 9;                             // floor -> ceil
    }
    for (std::vector<uint32_t>* w : {&no_discard, &no_floor}) {
        const std::vector<uint32_t> before = *w;
        CHECK(!nxrt::nvn::dither_per_pixel(*w));
        CHECK(*w == before);
    }
}

NXTEST(refuses_broken_words) {
    std::vector<uint32_t> w = test_shader();
    w.resize(w.size() - 3);
    w.back() = 0;
    const std::vector<uint32_t> before = w;
    CHECK(!nxrt::nvn::dither_per_pixel(w));
    CHECK(w == before);
    std::vector<uint32_t> none;
    CHECK(!nxrt::nvn::dither_per_pixel(none));
}

NXTEST(effect_fade_only_changes_the_two_matrix_coordinates) {
    const std::vector<uint32_t> original(std::begin(kEffectFadeSpv), std::end(kEffectFadeSpv));
    auto w = original;
    REQUIRE(nxrt::nvn::dither_per_pixel(w));
    CHECK(valid(w));
    // All original instructions remain. Only the two Fma coordinate operands
    // change. In particular the other division still feeds the colour output.
    REQUIRE(w.size() > original.size());
    size_t cursor = 5;
    int changed = 0;
    for (size_t i = 5; i < original.size(); i += original[i] >> 16) {
        const auto n = original[i] >> 16;
        while (cursor < w.size() && (w[cursor] != original[i] ||
               (n >= 3 && w[cursor + 2] != original[i + 2]))) {
            cursor += w[cursor] >> 16;
        }
        REQUIRE(cursor + n <= w.size());
        for (size_t j = 0; j < n; ++j) {
            if (w[cursor + j] == original[i + j]) continue;
            CHECK_EQ(original[i] & 0xffffu, 12u);  // OpExtInst
            CHECK_EQ(original[i + 4], 50u);       // Fma
            CHECK_EQ(j, 5u);
            CHECK(w[cursor + j] >= original[3]);
            ++changed;
        }
        cursor += n;
    }
    CHECK_EQ(changed, 2);
    const auto patched = w;
    CHECK(!nxrt::nvn::dither_per_pixel(w));
    CHECK(w == patched);

    // Partial matches must leave both axes and every unrelated scale use alone.
    for (int missing = 0; missing < 3; ++missing) {
        w = original;
        for (size_t i = 5; i < w.size(); i += w[i] >> 16) {
            const auto op = w[i] & 0xffffu;
            if (missing == 0 && op == 252) w[i] = (1u << 16) | 253u;  // Return instead of Kill
            if (missing == 1 && op == 43 && w[i + 3] == 0x3f70f0f1u) w[i + 3] = 0;
            if (missing == 2 && op == 12 && w[i + 4] == 50) {
                w[i + 5] = w[i - 2];
                break;
            }
        }
        const auto before = w;
        CHECK(!nxrt::nvn::dither_per_pixel(w));
        CHECK(w == before);
    }
}

NXTEST(xc3_cache_counts) {
    const char* d = std::getenv("NXTEST_XC3_SPIRV");
    std::error_code ec;
    if (!d || !*d || !fs::is_directory(d, ec)) {
        nxtest::skip("NXTEST_XC3_SPIRV not set");
        return;
    }
    const char* keep = std::getenv("NXTEST_DITHER_OUT");   // a folder for the patched shaders, to validate them all elsewhere
    int tried = 0, hits = 0, effects = 0, bad = 0;
    for (const auto& ent : fs::directory_iterator(d, ec)) {
        if (ent.path().extension() != ".spv") continue;
        std::ifstream f(ent.path(), std::ios::binary | std::ios::ate);
        std::vector<uint32_t> w(static_cast<size_t>(f.tellg()) / 4);
        f.seekg(0);
        f.read(reinterpret_cast<char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
        ++tried;
        const auto swaps = count_op(w, 198);   // OpBitwiseXor
        if (!nxrt::nvn::dither_per_pixel(w)) continue;
        if (!support_buffer_used(w)) ++bad;
        const bool effect = count_op(w, 198) > swaps;
        if ((effect ? ++effects : ++hits) <= 5 && !valid(w)) ++bad;
        if (keep && *keep) {
            std::ofstream o(fs::path(keep) / ent.path().filename(), std::ios::binary);
            o.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
        }
    }
    std::printf("  dither_per_pixel: %d scenery and %d effect shaders of %d\n", hits, effects, tried);
    CHECK_EQ(bad, 0);
    CHECK(hits > 2000 && hits < 4000);
}
