// SPDX-License-Identifier: GPL-3.0-or-later
// nxrt::nvn::blur_history (nvn_spirv_blur_history.h): against a shader written for this test, and against the shader cache of Xenoblade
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

#include "blur_history_spirv.inc"
#include "nvn/nvn_spirv_blur_history.h"
#include "nvn/nvn_spirv_nan.h"

NXTEST_GROUP(blur_history)

namespace {

namespace fs = std::filesystem;
const char* kSpirvVal = "C:\\VulkanSDK\\1.4.363.0\\Bin\\spirv-val.exe";
constexpr uint32_t kOne = 0x3f800000u, kEight = 0x41000000u;

std::vector<uint32_t> test_shader() { return {std::begin(kBlurHistorySpv), std::end(kBlurHistorySpv)}; }

// Addends of every Fma(x, 20, addend), as float bits, in the order of the code.
std::vector<uint32_t> addends(const std::vector<uint32_t>& w) {
    std::vector<uint32_t> value(w[3]), out;
    for (size_t i = 5; i < w.size() && (w[i] >> 16); i += w[i] >> 16) {
        const uint32_t op = w[i] & 0xffffu, len = w[i] >> 16;
        if (op == 43 && len == 4) value[w[i + 2]] = w[i + 3];
        if (op == 12 && len == 8 && w[i + 4] == 50 && value[w[i + 6]] == 0x41a00000u) out.push_back(value[w[i + 7]]);
    }
    return out;
}

// True, or spirv-val is not on this machine.
bool valid(const std::vector<uint32_t>& w) {
    std::error_code ec;
    if (!fs::is_regular_file(kSpirvVal, ec)) return true;
    const char* temp = std::getenv("TEMP");
    const fs::path tmp = fs::path(temp ? temp : ".") / "nxrt_blur_history.spv";
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
    }
    const std::string cmd = std::string("\"\"") + kSpirvVal + "\" --target-env vulkan1.3 \"" + tmp.string() + "\"\"";
    const bool ok = std::system(cmd.c_str()) == 0;
    fs::remove(tmp, ec);
    return ok;
}

}  // namespace

NXTEST(only_the_weight_of_the_new_frame_changes) {
    const std::vector<uint32_t> in = test_shader();
    std::vector<uint32_t> w = in;
    REQUIRE(nxrt::nvn::blur_history(w, 8.0f));
    const std::vector<uint32_t> before = addends(in), after = addends(w);
    REQUIRE(before.size() == 2 && after.size() == 2);
    CHECK(before[0] == kOne && before[1] == kOne);
    CHECK_EQ(after[0], kEight);
    CHECK_EQ(after[1], kOne);            // 0.5 / (|x| * 20 + 1) is something else
    CHECK_EQ(w.size(), in.size() + 4);   // one constant more
    CHECK(valid(w));
    const std::vector<uint32_t> once = w;
    CHECK(!nxrt::nvn::blur_history(w, 8.0f));   // the sum it looks for is gone
    CHECK(w == once);
}

// Another stage, or a shader with the division twice: not the pass this is for.
NXTEST(leaves_other_shaders_alone) {
    std::vector<uint32_t> vertex = test_shader(), twice = test_shader();
    uint32_t one = 0;
    for (size_t i = 5; i < vertex.size(); i += vertex[i] >> 16) {
        const uint32_t op = vertex[i] & 0xffffu;
        if (op == 15) vertex[i + 1] = 0;
        if (op == 43 && vertex[i + 3] == kOne) one = vertex[i + 2];
    }
    REQUIRE(one != 0);
    size_t last = 0;
    for (size_t i = 5; i < twice.size(); i += twice[i] >> 16)
        if ((twice[i] & 0xffffu) == 136) last = i;
    REQUIRE(last != 0);
    twice[last + 3] = one;   // 0.5 / sum -> 1.0 / sum
    for (std::vector<uint32_t>* w : {&vertex, &twice}) {
        const std::vector<uint32_t> before = *w;
        CHECK(!nxrt::nvn::blur_history(*w, 8.0f));
        CHECK(*w == before);
    }
}

NXTEST(refuses_broken_words) {
    std::vector<uint32_t> w = test_shader();
    w.resize(w.size() - 3);
    w.back() = 0;
    const std::vector<uint32_t> before = w;
    CHECK(!nxrt::nvn::blur_history(w, 8.0f));
    CHECK(w == before);
    std::vector<uint32_t> none;
    CHECK(!nxrt::nvn::blur_history(none, 8.0f));
}

NXTEST(xc3_cache_counts) {
    const char* d = std::getenv("NXTEST_XC3_SPIRV");
    std::error_code ec;
    if (!d || !*d || !fs::is_directory(d, ec)) {
        nxtest::skip("NXTEST_XC3_SPIRV not set");
        return;
    }
    int tried = 0, hits = 0, bad = 0;
    for (const auto& ent : fs::directory_iterator(d, ec)) {
        if (ent.path().extension() != ".spv") continue;
        std::ifstream f(ent.path(), std::ios::binary | std::ios::ate);
        std::vector<uint32_t> w(static_cast<size_t>(f.tellg()) / 4);
        f.seekg(0);
        f.read(reinterpret_cast<char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
        ++tried;
        // Match move_pool_arrays: saturation becomes NClamp before the history pass.
        nxrt::nvn::fix_nan_minmax(w);
        const auto original_size = w.size();
        if (!nxrt::nvn::blur_history(w, 8.0f)) continue;
        // Four selects become smooth ramps. The two negative sides need negation.
        CHECK_EQ(w.size(), original_size + 24);
        int ramps = 0, capped = 0;
        uint32_t cap = 0;
        for (size_t i = 5; i < w.size(); i += w[i] >> 16) {
            const auto op = w[i] & 0xffffu;
            if (op == 43 && (w[i] >> 16) == 4 && w[i + 3] == 0x3c23d70au) cap = w[i + 2];
            if (op != 12 || (w[i] >> 16) != 8) continue;
            if (w[i + 4] == 49) ++ramps;
            if (w[i + 4] == 81 && w[i + 7] == cap) ++capped;
        }
        CHECK_EQ(ramps, 4);
        CHECK_EQ(capped, 4);
        // If the motion scale differs, keep the original cutoffs and only
        // apply the existing history weight. Never convert just some sides.
        std::vector<uint32_t> other(original_size);
        f.seekg(0);
        f.read(reinterpret_cast<char*>(other.data()), static_cast<std::streamsize>(other.size() * 4));
        nxrt::nvn::fix_nan_minmax(other);
        for (size_t i = 5; i < other.size(); i += other[i] >> 16)
            if ((other[i] & 0xffffu) == 43 && (other[i] >> 16) == 4 && other[i + 3] == 0x42c80000u)
                other[i + 3] = 0x42480000u;  // 100 -> 50
        REQUIRE(nxrt::nvn::blur_history(other, 8.0f));
        CHECK_EQ(other.size(), original_size + 4);
        CHECK(valid(other));
        ++hits;
        bad += !valid(w);
        std::printf("  blur_history: %s\n", ent.path().stem().string().c_str());
    }
    std::printf("  blur_history: %d of %d shaders\n", hits, tried);
    CHECK_EQ(bad, 0);
    CHECK_EQ(hits, 2);
}
