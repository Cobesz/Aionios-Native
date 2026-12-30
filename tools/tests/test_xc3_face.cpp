// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../xc3/src/xc3_face.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
    using namespace xc3::face;
    assert(expression("mouth_test") && expression("lash_test") && expression("brow_test"));
    assert(!expression("mouth") && !expression("show_mouth") && !expression("face_visible"));
    assert(!expression("eyepatch") && !expression("dirt") && !expression(""));

    assert(paired(1, 1, false));
    assert(!paired(1, 1, true));
    assert(paired(2, 2, true));
    assert(paired(3, 2, false) && paired(2, 3, false) && paired(3, 3, true));
    assert(!paired(1, 2, false) && !paired(2, 1, false));
    assert(!paired(1, 3, false) && !paired(3, 1, false));
    assert(!paired(0, 1, false) && !paired(1, 0, false));
    for (int f = 4; f <= 255; ++f) {
        assert(!paired(f, 1, false));
        assert(!paired(2, f, false));
    }
}
