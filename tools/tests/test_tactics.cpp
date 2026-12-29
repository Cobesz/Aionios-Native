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

    assert(Visit::pilot(2, true, true) == 2);   // keep the game's pending choice
    assert(Visit::pilot(0, true, true) == 1);
    assert(Visit::pilot(0, false, true) == 2);
    assert(Visit::pilot(0, false, false) == 0);
    for (int pair = 0; pair != 3; ++pair) {
        Visit v{81, pair, Visit::Starting, 0, 1, uint8_t(pair * 2), uint8_t(pair * 2 + 1)};
        assert(v.next(true, false, true, false, true, 6, false) == Visit::Wait);
        assert(v.next(true, true, false, false, true, 6, false) == Visit::TakeForm);
        v.phase = Visit::Switching;
        assert(v.next(true, true, false, false, true, 6, false) == Visit::Wait);
        assert(v.next(true, true, false, true, false, 7, false) == Visit::Wait);
        assert(v.phase == Visit::Controlling);
        Visit end = v, manual = v, expired = v;
        end.phase = Visit::Returning;
        assert(end.next(true, true, false, true, false, 7, false) == Visit::RestoreHero);
        assert(manual.next(true, true, false, false, false, 12, false) == Visit::Cancel);
        assert(expired.next(true, false, false, false, false, v.first, true) == Visit::Wait);
        assert(expired.next(true, false, false, false, false, v.second, false) == Visit::RestoreHero);
        assert(v.next(false, true, false, true, false, 7, false) == Visit::RestoreHero);
    }
    Visit refused{81, 0, Visit::Starting};
    // The form is still busy at battle end. The battle lock stays on after the pilot takes over.
    Visit busy{81, 1, Visit::Returning, 0, 123, 2, 3};
    assert(busy.next(true, true, true, true, false, 9, false) == Visit::Wait);
    assert(busy.next(false, true, true, true, false, 9, true) == Visit::Wait);
    assert(busy.next(false, false, true, false, false, 2, true) == Visit::Wait);
    assert(busy.next(false, false, false, false, false, 2, true) == Visit::ReturnField);
    busy.field_pilot = 56;
    assert(busy.next(false, false, false, false, false, 3, true) == Visit::ReturnField);
    assert(!busy.field_pilot);
    busy.field_pilot = 62;
    assert(busy.next(false, false, false, false, false, 4, true) == Visit::Cancel);
    assert(!busy.field_pilot);
    busy.waiting = 90;
    assert(busy.next(false, false, false, false, false, 3, true) == Visit::Cancel);
    Visit art{81, 1, Visit::Returning, 66, 123, 2, 3};
    for (int tick = 0; tick < 90; ++tick) {
        assert(art.next(false, false, false, false, false, 2, true) == Visit::ReturnField);
        assert(art.waiting == unsigned(tick + 1));
    }
    assert(art.next(false, false, false, false, false, 2, true) == Visit::Cancel);
    assert(art.next(true, false, false, false, false, 2, false) == Visit::Cancel);
    assert(refused.next(true, false, false, false, true, 6, false) == Visit::Cancel);
    Visit blocked{81, 0, Visit::Starting};
    for (int i = 0; i < 120; ++i)
        assert(blocked.next(true, false, true, false, true, 6, false) == Visit::Wait);
    Visit slow = blocked;
    assert(slow.next(true, true, false, false, true, 6, false) == Visit::TakeForm);
    for (int i = 120; i < 180; ++i)
        assert(blocked.next(true, false, true, false, true, 6, false) == Visit::Wait);
    assert(blocked.next(true, false, true, false, true, 6, false) == Visit::Cancel);
}
