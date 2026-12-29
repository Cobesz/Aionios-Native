// SPDX-License-Identifier: GPL-3.0-or-later
// Offer the Items page's localized "Mark All as Checked" action in Tips and Training Drills.
// Only a press handled by the open list can acknowledge entries. Use the same setters as selecting one row.
#include "xc3_mark_checked.h"

#include <cstring>
#include <initializer_list>

#include "nxrt/abi.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace xc3::mark_checked {
namespace {
constexpr uint64_t kWorld = 0x9f5460, kTables = 0x356d50, kDraw = 0x82ee80, kSound = 0x73d640;
constexpr uint64_t kTipIndex = 0x73e040, kTipState = 0x366410, kReadTip = 0x8d5c00;
constexpr uint64_t kDrillKnown = 0x33a0a0, kDrillRead = 0x33a170, kReadDrill = 0x978500;
uint64_t base;

struct Menu {
    uint16_t row;
    uint32_t key;
    uint64_t show, event, list, world;
    nxrt::GuestFn original_show = nullptr, original_event = nullptr;
    bool enabled = false;
};
Menu tips{38, 0xc748e504, 0xaca1c0, 0xacbd70, 0x790, 0x6d8};
Menu drills{34, 0x26b96edd, 0xb8ffd0, 0xb93c30, 0x868, 0x758};

template<class T> T read(uint64_t addr) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(addr), sizeof value);
    return value;
}

uint64_t call(Ctx* c, uint64_t fn, uint64_t a, uint64_t b = 0, uint64_t d = 0) {
    c->x[0] = a; c->x[1] = b; c->x[2] = d;
    nxrt::dispatch_call(c, base + fn);
    return c->x[0];
}

uint8_t* rows(uint64_t tables, unsigned number, unsigned count, unsigned stride) {
    const auto table = read<uint64_t>(tables + 8 * number);
    if (!table || !nxrt::mem::is_mapped(table, 0x30) || read<uint32_t>(table) != 0x54414442 ||
        read<uint32_t>(table + 0xc) != count ||
        read<uint32_t>(table + 0x10) != 1 || read<uint32_t>(table + 0x24) != stride) return 0;
    const auto offset = read<uint32_t>(table + 0x20);
    return offset >= 0x30 && offset <= 0x10000 && nxrt::mem::is_mapped(table + offset, count * stride) ? reinterpret_cast<uint8_t*>(table + offset) : nullptr;
}

// MNU_InputPad supplies both the prompt and the binding. Leave unfamiliar layouts and occupied slots alone.
bool bind(Ctx* c, const Menu& menu, uint64_t page) {
    const auto world = call(c, kWorld, page);
    const auto tables = world ? call(c, kTables, world) : 0;
    if (!tables || !nxrt::mem::is_mapped(tables, 8 * 341)) return false;
    auto* pads = rows(tables, 340, 135, kPadStride);
    const auto* actions = rows(tables, 339, 253, 17);
    return pads && actions && bind_zr(pads + (47 - 1) * kPadStride, actions + (kMark - 1) * 17,
                                      pads + (menu.row - 1) * kPadStride, menu.key);
}

template<Menu& menu> void show(Ctx* c) {
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    menu.enabled = bind(c, menu, c->x[0]);
    std::memcpy(c, &saved, sizeof saved);
    menu.original_show(c);
}

unsigned check(Ctx* c, const Menu& menu, uint64_t page, uint64_t list, uint64_t world) {
    if (&menu == &tips) {
        const auto entries = page + 0x1388;
        if (!nxrt::mem::is_mapped(entries, kTipCount * kTipStride)) return 0;
        // The save numbers tips differently. The game's single-row handler takes the original ID.
        return check_tips(reinterpret_cast<const uint8_t*>(entries),
            [&](unsigned id) { return call(c, kTipState, world, call(c, kTipIndex, id)); },
            [&](unsigned id) { call(c, kReadTip, list, 0, id); });
    }
    return check_drills(
        [&](unsigned i) { return call(c, kDrillKnown, world, i) & 1; },
        [&](unsigned i) { return call(c, kDrillRead, world, i) & 1; },
        [&](unsigned i) { call(c, kReadDrill, list, 0, i); });
}

template<Menu& menu> void event(Ctx* c) {
    const auto page = read<uint64_t>(c->x[0] + 0x18), e = c->x[1];
    if (!menu.enabled || !page || !e || read<uint16_t>(e) != menu.row || read<uint32_t>(e + 4) != kAction ||
        (read<uint8_t>(e + 8) & 4) || (&menu == &drills && read<uint32_t>(page + 0x2550) != 0)) {
        menu.original_event(c);
        return;
    }
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    const auto list = read<uint64_t>(page + menu.list), world = call(c, kWorld, page);
    if (list && world && nxrt::mem::is_mapped(list, menu.world + 8) && read<uint64_t>(list + menu.world) == world) {
        const unsigned changed = check(c, menu, page, list, world);
        NXLOG_I("xc3", "Mark All as Checked: %u %s", changed, &menu == &tips ? "tips" : "drills");
        call(c, kDraw, list);
        call(c, kSound, world);
    }
    std::memcpy(c, &saved, sizeof saved);
    c->x[0] = 1;
}

template<Menu& menu> void install_menu() {
    menu.original_show = nxrt::fn_lookup(base + menu.show);
    menu.original_event = nxrt::fn_lookup(base + menu.event);
    if (!menu.original_show || !menu.original_event) return;
    nxrt::fn_register(base + menu.show, show<menu>);
    nxrt::fn_register(base + menu.event, event<menu>);
}
}  // namespace

void install(uint64_t main_base) {
    base = main_base;
    for (auto fn : {kWorld, kTables, kDraw, kSound, kTipIndex, kTipState, kReadTip, kDrillKnown, kDrillRead, kReadDrill})
        if (!nxrt::fn_lookup(base + fn)) {
            NXLOG_W("xc3", "Mark All as Checked: a game function is missing");
            return;
        }
    install_menu<tips>();
    install_menu<drills>();
}
}  // namespace xc3::mark_checked
