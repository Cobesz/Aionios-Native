// SPDX-License-Identifier: GPL-3.0-or-later
// [pad] confirm_a in the play settings file (src/gfx/play/play_config.cpp).
#include "test_framework.h"

#include "../src/gfx/play/play_types.h"

NXTEST_GROUP(confirm_a_config)

using namespace nxrt::play;

NXTEST(confirm_a_default_and_round_trip) {
    Settings s = default_settings();
    CHECK(!s.pad.confirm_a);
    std::string err;
    REQUIRE(parse_settings("[pad]\nconfirm_a = 1\n", &s, &err));
    CHECK(err.empty());
    CHECK(s.pad.confirm_a);
    const std::string text = format_settings(s);
    CHECK(text.find("\nconfirm_a = 1\n") != std::string::npos);
    Settings r;
    REQUIRE(parse_settings(text, &r, &err));
    CHECK(err.empty());
    CHECK(r.pad.confirm_a);
    CHECK(format_settings(r) == text);
}

NXTEST(confirm_a_absent_is_off) {
    Settings s;
    std::string err;
    s.pad.confirm_a = true;
    REQUIRE(parse_settings(format_settings(default_settings()), &s, &err));
    CHECK(err.empty());
    CHECK(!s.pad.confirm_a);
}
