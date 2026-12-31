// SPDX-License-Identifier: GPL-3.0-or-later
// nxrt::nvn::exact_halves (nvn_spirv_exact_halves.h): against a shader written for this test, and against the shader cache of Xenoblade
// Chronicles 3. That cache is game-derived data: it is read at run time from the folder in NXTEST_XC3_SPIRV (a cache's spirv folder) and
// never copied into the repository. The case that needs it skips when it is not set.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "test_framework.h"

#include "exact_halves_spirv.inc"
#include "nvn/nvn_spirv_exact_halves.h"

NXTEST_GROUP(exact_halves)

namespace {

namespace fs = std::filesystem;
const char* kSpirvVal = "C:\\VulkanSDK\\1.4.363.0\\Bin\\spirv-val.exe";
enum : uint32_t { kExtInst = 12, kEntryPoint = 15, kBitcast = 124, kAnd = 199, kPackHalf = 58 };

std::vector<uint32_t> plain() { return {std::begin(kExactHalvesSpv), std::end(kExactHalvesSpv)}; }

int count(const std::vector<uint32_t>& w, uint32_t op) {
    int n = 0;
    for (size_t i = 5; i < w.size() && (w[i] >> 16); i += w[i] >> 16) n += (w[i] & 0xffffu) == op;
    return n;
}

// The packHalf2x16 of a shader, and those whose value comes straight from cleared bits.
struct Packs { int all = 0, cleared = 0; };
Packs packs(const std::vector<uint32_t>& w) {
    Packs p;
    std::map<uint32_t, uint32_t> cast_of;
    std::set<uint32_t> cut;
    for (size_t i = 5; i < w.size() && (w[i] >> 16); i += w[i] >> 16) {
        const uint32_t op = w[i] & 0xffffu, len = w[i] >> 16;
        if (op == kBitcast) cast_of[w[i + 2]] = w[i + 3];
        if (op == kAnd) cut.insert(w[i + 2]);
        if (op != kExtInst || len != 6 || w[i + 4] != kPackHalf) continue;
        ++p.all;
        const auto c = cast_of.find(w[i + 5]);
        p.cleared += c != cast_of.end() && cut.count(c->second);
    }
    return p;
}

// True, or spirv-val is not on this machine.
bool valid(const std::vector<uint32_t>& w) {
    std::error_code ec;
    if (!fs::is_regular_file(kSpirvVal, ec)) return true;
    const char* temp = std::getenv("TEMP");
    const fs::path tmp = fs::path(temp ? temp : ".") / "nxrt_exact_halves.spv";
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

NXTEST(bits_beyond_a_half_are_cleared_first) {
    std::vector<uint32_t> w = plain();
    REQUIRE(packs(w).all == 2);
    CHECK_EQ(packs(w).cleared, 0);
    REQUIRE(nxrt::nvn::exact_halves(w));
    CHECK_EQ(packs(w).all, 2);
    CHECK_EQ(packs(w).cleared, 2);
    CHECK_EQ(count(w, kAnd), 2);
    CHECK_EQ(count(w, kExtInst), 3);    // floor() stays
    CHECK(valid(w));
}

NXTEST(refuses_broken_words) {
    std::vector<uint32_t> w = plain();
    w.resize(w.size() - 3);             // in the middle of an instruction
    w.back() = 0;
    const std::vector<uint32_t> before = w;
    CHECK(!nxrt::nvn::exact_halves(w));
    CHECK(w == before);
    std::vector<uint32_t> none;
    CHECK(!nxrt::nvn::exact_halves(none));
}

// Every vertex shader of the cache that writes halves is changed; spirv-val looks at one in fifty.
NXTEST(xc3_cache_counts) {
    const char* d = std::getenv("NXTEST_XC3_SPIRV");
    std::error_code ec;
    if (!d || !*d || !fs::is_directory(d, ec)) {
        nxtest::skip("NXTEST_XC3_SPIRV not set");
        return;
    }
    int vertex = 0, with = 0, hits = 0, bare = 0, bad = 0;
    for (const auto& ent : fs::directory_iterator(d, ec)) {
        if (ent.path().extension() != ".spv") continue;
        std::ifstream f(ent.path(), std::ios::binary | std::ios::ate);
        std::vector<uint32_t> w(static_cast<size_t>(f.tellg()) / 4);
        f.seekg(0);
        f.read(reinterpret_cast<char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
        bool is_vertex = false;
        for (size_t i = 5; i < w.size() && (w[i] >> 16); i += w[i] >> 16)
            if ((w[i] & 0xffffu) == kEntryPoint) { is_vertex = w[i + 1] == 0; break; }
        if (!is_vertex) continue;
        ++vertex;
        with += packs(w).all > 0;
        if (!nxrt::nvn::exact_halves(w)) continue;
        bare += packs(w).all - packs(w).cleared;
        if (++hits % 50 == 0) bad += !valid(w);
    }
    std::printf("  exact_halves: %d of %d vertex shaders\n", hits, vertex);
    CHECK(hits > 0);
    CHECK_EQ(hits, with);
    CHECK_EQ(bare, 0);
    CHECK_EQ(bad, 0);
}
