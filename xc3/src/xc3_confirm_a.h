// SPDX-License-Identifier: GPL-3.0-or-later
// [pad] confirm_a: the bottom face button (Xbox A / PlayStation Cross) confirms in menus, dialogs and the field, while
// combat, Chain Attacks and the ZL shortcuts overlay keep positional buttons. The runtime maps the pad; this is the
// decision and the context snapshot shared by the input poll, the prompt watcher and the frame gate.
#pragma once

namespace xc3::confirm_a {

// Bottom face button sends Switch A (confirm) in the menu/field context. label_abxy already swaps every face button by
// label; confirm_a swaps A/B only in that context, and only for a non-Nintendo pad (a Switch pad keeps its own layout).
constexpr bool swap_ab(bool label_abxy, bool confirm_a, bool active_context, bool non_switch_pad = true) {
    return label_abxy || (confirm_a && non_switch_pad && active_context);
}

// Xbox / PlayStation prompt icons need A/B swapped (but not X/Y) in the same context, only when the layout itself is
// positional and the active prompt style is not the game's own Switch icons (a Switch pad, keyboard/mouse or the Switch style).
constexpr bool prompt_swap(bool label_abxy, bool confirm_a, bool active_context) {
    return !label_abxy && confirm_a && active_context;
}

// Refreshed once a frame by xc3_hud_tick: not in a battle, Chain Attack or the ZL shortcuts overlay (title, menus,
// dialogs and the field all use the option). Safe from the input thread.
bool active_context();

}  // namespace xc3::confirm_a
