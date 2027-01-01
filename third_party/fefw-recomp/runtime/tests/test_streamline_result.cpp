// SPDX-License-Identifier: GPL-3.0-or-later
// Streamline's warning that video memory is over its budget is not a failure: DLSS and frame generation go on.
#include "../src/gfx/extras/streamline_result.h"
#include "test_framework.h"

NXTEST_GROUP(streamline_result)

NXTEST(the_memory_warning_counts_as_done_and_every_error_does_not) {
    using nxrt::extras::streamline_done;
    using nxrt::extras::streamline_over_budget;
    CHECK(static_cast<int>(sl::Result::eWarnOutOfVRAM) == 39);   // the number in players' logs
    CHECK(streamline_done(sl::Result::eOk) && !streamline_over_budget(sl::Result::eOk));
    CHECK(streamline_done(sl::Result::eWarnOutOfVRAM) && streamline_over_budget(sl::Result::eWarnOutOfVRAM));
    for (int i = 1; i < static_cast<int>(sl::Result::eWarnOutOfVRAM); ++i) {
        CHECK(!streamline_done(static_cast<sl::Result>(i)));
        CHECK(!streamline_over_budget(static_cast<sl::Result>(i)));
    }
}
