// SPDX-License-Identifier: GPL-3.0-or-later
// [pad] confirm_a: the menu/field context snapshot (xc3_confirm_a.h).
#include "xc3_confirm_a.h"

#include "xc3_ui_nodes.h"

namespace xc3::confirm_a {

bool active_context() { return xc3_hud_confirm_a_context(); }

}  // namespace xc3::confirm_a
