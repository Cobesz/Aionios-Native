// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "nvn/nvn_support_scales.h"

NXTEST_GROUP(support_scales)

namespace {
using namespace nxrt::nvn::be::gpu;

SupportScales layout(int count, int slot) {
    SupportScales key;
    key.frag_count = count;
    key.set(0, 4.f / 3.f);
    key.set(slot, -4.f / 3.f);
    return key;
}

struct SameBucket {
    size_t operator()(const SupportScales&) const noexcept { return 0; }
};

template<class Hash>
void check_pair(const SupportScales& a, const SupportScales& b) {
    SupportScaleCache<int, Hash> cache;
    cache.insert(a, 1);
    CHECK(cache.find(b) == nullptr);
    cache.insert(b, 2);
    REQUIRE(cache.find(b));
    CHECK_EQ(*cache.find(b), 2);
    REQUIRE(cache.find(a));
    CHECK_EQ(*cache.find(a), 1);
    REQUIRE(cache.find(b));
    CHECK_EQ(*cache.find(b), 2);
    cache.clear();
    CHECK(cache.find(b) == nullptr);
    CHECK(cache.find(a) == nullptr);
}
}  // namespace

NXTEST(battle_particle_layouts_in_both_orders) {
    // These pairs used to produce identical keys before the first multiply.
    for (int count : {3, 4}) {
        auto a = layout(count, 2), b = layout(count + 4, 3);
        check_pair<SupportScaleHash>(a, b);
        check_pair<SupportScaleHash>(b, a);
        check_pair<SameBucket>(a, b);
        check_pair<SameBucket>(b, a);
    }
    check_pair<SameBucket>(layout(4, 3), layout(8, 2));
}

NXTEST(count_sign_value_and_high_slots_are_distinct) {
    const auto a = layout(3, 2);
    check_pair<SameBucket>(a, layout(7, 2));
    auto b = a;
    b.set(2, 4.f / 3.f);
    check_pair<SameBucket>(a, b);
    b.set(2, -2.f);
    check_pair<SameBucket>(a, b);
    b = a;
    b.set(64, 2.f);
    check_pair<SameBucket>(a, b);
    b.set(72, -2.f);
    b.set(63, 2.f);
    auto c = b;
    c.set(72, 2.f);
    check_pair<SameBucket>(c, b);
    std::array<int, 5> expected{0, 2, 63, 64, 72};
    size_t n = 0;
    b.for_each_slot([&](int slot) {
        CHECK(n < expected.size() && expected[n] == slot);
        ++n;
    });
    CHECK_EQ(n, expected.size());
}
