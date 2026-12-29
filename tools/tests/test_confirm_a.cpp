// SPDX-License-Identifier: GPL-3.0-or-later
// Pure decisions of [pad] confirm_a (xc3/src/xc3_confirm_a.h): menus and the field swap A/B, combat/shortcuts do not.
#include "../../xc3/src/xc3_confirm_a.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <initializer_list>
#include <cstdio>

int main() {
    using namespace xc3::confirm_a;
    // Off: unchanged, whatever the context.
    for (bool label : {false, true})
        for (bool open : {false, true}) {
            assert(swap_ab(label, false, open) == label);
            assert(!prompt_swap(label, false, open));
        }
    // On, menus/field: swap A/B for input and prompts; with label layout the game already swaps everything.
    assert(swap_ab(false, true, true));
    assert(swap_ab(true, true, true));
    assert(prompt_swap(false, true, true));
    assert(!prompt_swap(true, true, true));
    // On, battle/shortcuts context: positional, unchanged.
    assert(!swap_ab(false, true, false));
    assert(!prompt_swap(false, true, false));
    assert(swap_ab(true, true, false));
    assert(!prompt_swap(true, true, false));
    // A Switch pad never gets the confirm-A swap; the existing label layout still applies.
    assert(!swap_ab(false, true, true, false));
    assert(swap_ab(true, true, true, false));
    std::puts("confirm_a: ok");
}
