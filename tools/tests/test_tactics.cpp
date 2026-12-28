// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../xc3/src/xc3_tactics.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

using namespace xc3::tactics;

int main() {
    for (int i = -1; i < 256; ++i) {
        const auto saved = Orders::decode(i);
        assert(saved.encode() == (i >= 0 && i < 48 && !(i & kCycle) ? i : 0));
    }

    Orders main, fr;
    main.accept(kFocus, kFocus | kFollow, 2, false);
    assert(main.encode() == 1);  // the battle set Follow itself
    main.accept(kCycle, kCycle, 1, false);
    assert(main.encode() == 17);
    main.accept(kCycle, kCycle, 2, false);
    main.accept(kFusion, kFusion, 0, false);
    main = Orders::decode(main.encode());
    uint8_t active = kFollow, combo = 0;
    main.apply(active, combo, false, true);
    assert(active == (kFocus | kFollow) && combo == 2);
    combo = 1;
    main.apply(active, combo, false, false);
    assert(active == kToggles && combo == 1);  // keep an existing choice
    main.accept(kFocus, 0, 0, false);
    assert(main.flags == kFusion && main.combo == 2);
    main.accept(kCycle, 0, 0, false);
    assert(main.combo == 0);

    fr.accept(kCycle | kFollow, kFollow, 1, true);
    assert(fr.encode() == kFollow);
    active = combo = 0;
    Orders::decode(17).apply(active, combo, true, false);
    assert(active == kFocus && combo == 0);
    assert(pair_for(0x1000) == 0 && pair_for(0x4000) == 1 && pair_for(0x8000) == 2);
    assert(pair_for(0) == -1 && pair_for(0x2000) == -1 && pair_for(0x5000) == -1);
}
