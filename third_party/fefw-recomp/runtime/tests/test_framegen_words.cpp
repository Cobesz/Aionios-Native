// SPDX-License-Identifier: GPL-3.0-or-later
// The shared [dlss] frame_gen word parser: one FSR choice, legacy fsr3/fsr4 accepted as FSR (auto 4/3).
#include "../src/gfx/extras/framegen_words.h"
#include "test_framework.h"

NXTEST_GROUP(framegen_words)

NXTEST(frame_gen_words_unify_fsr_and_keep_legacy_aliases) {
    bool known = true;
    CHECK(nxrt::extras::framegen_parse_word("0", &known) == 0 && known);
    CHECK(nxrt::extras::framegen_parse_word("off", &known) == 0 && known);
    CHECK(nxrt::extras::framegen_parse_word("1", &known) == 1 && known);
    CHECK(nxrt::extras::framegen_parse_word("DLSS", &known) == 1 && known);
    CHECK(nxrt::extras::framegen_parse_word("2", &known) == 2 && known);
    CHECK(nxrt::extras::framegen_parse_word("4", &known) == 4 && known);
    CHECK(nxrt::extras::framegen_parse_word("dynamic", &known) == 4 && known);
    for (const char* w : {"fsr", "FSR", "fsr3", "fsr4", "3", "5"}) {
        CHECK(nxrt::extras::framegen_parse_word(w, &known) == 3 && known);
    }
    CHECK(nxrt::extras::framegen_parse_word("bogus", &known) == 0 && !known);
}
