// SPDX-License-Identifier: GPL-3.0-or-later
// Offer the Items page's localized "Mark All as Checked" action in other lists with unread markers.
// Only a press handled by the open list can acknowledge entries. Use the same setters as selecting one row.
#include "xc3_mark_checked.h"

#include <cstring>
#include <initializer_list>
#include <vector>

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

struct Page;
struct Guide {
    const char* name;
    unsigned (*check)(const Page&);
    uint16_t row;
    uint32_t key;
    unsigned button = kZR;
    bool enabled = false;
};
struct Menu {
    uint64_t show, event;
    unsigned page_size;
    Guide guide;
    Guide alternate{};
    nxrt::GuestFn original_show = nullptr, original_event = nullptr;
};

template<class T> T read(uint64_t addr) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(addr), sizeof value);
    return value;
}

uint64_t call(Ctx* c, uint64_t fn, uint64_t a, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0) {
    c->x[0] = a; c->x[1] = b; c->x[2] = d; c->x[3] = e;
    nxrt::dispatch_call(c, base + fn);
    return c->x[0];
}

uint8_t* rows(uint64_t tables, unsigned number, unsigned count, unsigned stride) {
    const auto table = read<uint64_t>(tables + 8 * number);
    if (!table || !nxrt::mem::is_mapped(table, 0x30) || read<uint32_t>(table) != 0x54414442 ||
        read<uint32_t>(table + 0xc) != count ||
        read<uint32_t>(table + 0x10) != 1 || read<uint32_t>(table + 0x24) != stride) return nullptr;
    const auto offset = read<uint32_t>(table + 0x20);
    if (offset < 0x30 || offset > 0x10000 || !nxrt::mem::is_mapped(table + offset, count * stride)) return nullptr;
    return reinterpret_cast<uint8_t*>(table + offset);
}

// MNU_InputPad supplies both the prompt and the binding. Leave unfamiliar layouts and occupied slots alone.
bool bind(Ctx* c, const Guide& menu, uint64_t page) {
    const auto world = call(c, kWorld, page);
    const auto tables = world ? call(c, kTables, world) : 0;
    if (!tables || !nxrt::mem::is_mapped(tables, 8 * 341)) return false;
    auto* pads = rows(tables, 340, 135, kPadStride);
    const auto* actions = rows(tables, 339, 253, 17);
    return pads && actions && bind_button(
        pads + (47 - 1) * kPadStride, actions + (kMark - 1) * 17,
        pads + (menu.row - 1) * kPadStride, menu.key, menu.button);
}

template<Menu& menu> void show(Ctx* c) {
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    menu.guide.enabled = bind(c, menu.guide, saved.x[0]);
    if (menu.alternate.row) menu.alternate.enabled = bind(c, menu.alternate, saved.x[0]);
    std::memcpy(c, &saved, sizeof saved);
    menu.original_show(c);
}

struct Page {
    Ctx* c;
    uint64_t page, world;
    uint32_t field(unsigned offset) const { return read<uint32_t>(page + offset); }
    uint64_t ptr(unsigned offset) const { return read<uint64_t>(page + offset); }
    void draw(unsigned offset) const {
        const auto list = ptr(offset);
        if (list && nxrt::mem::is_mapped(list, 0x20)) call(c, kDraw, list);
    }
};

// Match the Affinity Chart's own badge scan. Unmet characters and undiscovered colonies
// can have pending flags too, so checking every ID in the save would lose future notifications.
unsigned check_affinity(const Page& p) {
    auto [c, page, world] = p;
    if (read<uint8_t>(page + 0x1819)) return 0;
    const auto tables = call(c, kTables, world);
    if (!tables || !nxrt::mem::is_mapped(tables, 0x1e80)) return 0;
    const auto nodes = call(c, 0x31cd10, tables, 0x127);
    const auto people = call(c, 0x31cd10, tables, 0x102);
    for (auto table : {nodes, people}) {
        if (!table || !nxrt::mem::is_mapped(table, 0x20)) return 0;
        const auto data = read<uint64_t>(table + 0x18);
        if (!data || !nxrt::mem::is_mapped(data, 0x30) || read<uint32_t>(data) != 0x54414442) return 0;
    }
    const unsigned first = call(c, 0x312090, nodes), last = call(c, 0x3120a0, nodes);
    if (!first || first > last || last > 999) return 0;
    std::vector<uint64_t> colonies(0xc370 / 8);
    const auto list = reinterpret_cast<uintptr_t>(colonies.data());
    call(c, 0x7399c0, list, world);
    call(c, 0x739a20, list, 0);
    const auto count = read<uint64_t>(list + 0x7d0);
    if (count > 1000) return 0;
    unsigned changed = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto id = read<uint16_t>(list + 2 * i);
        if (!id || id >= 814 || !(call(c, 0x337790, world, id) & 1)) continue;
        call(c, 0x337710, world, id, 0);
        ++changed;
    }
    for (unsigned id = first; id <= last; ++id) {
        if (!(call(c, 0x3382e0, world, id) & 1)) continue;
        uint64_t npc[4]{};
        const auto obj = reinterpret_cast<uintptr_t>(npc);
        call(c, 0x7049c0, obj, world, id);
        const auto key = call(c, 0x704a60, obj) & 0xffff;
        const auto row = call(c, 0xe1c7f0, people + 0x18, key);
        const bool visible = row && nxrt::mem::is_mapped(row, 0x37) &&
            call(c, 0x364930, world, read<uint16_t>(row + 0x35)) == 2 && (call(c, 0x704bc0, obj) & 0xffff);
        call(c, 0x704a10, obj);
        if (!visible) continue;
        call(c, 0x338260, world, id, 0);
        ++changed;
    }
    return changed;
}

// The Arts picker has a separate list for each slot. Match the badge check and
// the three acknowledgement paths used by its cursor, without equipping an Art.
unsigned check_arts(const Page& p) {
    auto [c, page, world] = p;
    const auto panel = p.ptr(0x60c8);
    if (p.field(0x60f4) != 1 || read<uint8_t>(page + 0x6358) || !panel ||
        !nxrt::mem::is_mapped(panel, 0x5c88) || read<uint64_t>(panel + 0x68) != world ||
        read<uint8_t>(panel + 0x5190) || (call(c, 0x819230, panel + 0x5c68) & 1)) return 0;
    const Page picker{c, panel, world};
    const auto tab = picker.field(0x5110), who = picker.field(0x84), mode = picker.field(0x80);
    if (!picker.field(0x5118) || tab > 6 || !who || who > 44) return 0;
    const auto begin = picker.ptr(0x5030 + tab * 32), end = picker.ptr(0x5038 + tab * 32);
    if (!valid_list(begin, end, 16, 1024) ||
        !nxrt::mem::is_mapped(begin, end - begin)) return 0;
    const uint64_t kind = read<uint8_t>(panel + 0x5180) == 1 ? 1 :
                          read<uint8_t>(panel + 0x5191) ? 2 : 0;
    if (!kind && mode == 1) return 0;
    unsigned changed = 0;
    for (auto entry = begin; entry < end; entry += 16) {
        const auto id = read<uint16_t>(entry);
        const uint64_t key = who | (uint64_t{id} << 32) | (kind << 48);
        if (!id || !(call(c, 0x8af3a0, panel, key, mode) & 1)) continue;
        if (kind == 2) call(c, 0x33a5a0, world, id, 0);
        else call(c, kind == 1 ? 0x338510 : 0x338340, world, who, id, 0);
        ++changed;
    }
    if (changed) {
        // The game enables badge drawing just for this redraw while the picker is active.
        auto& badges = *reinterpret_cast<uint8_t*>(panel + 0x5192);
        const auto saved = badges;
        badges = 1;
        picker.draw(0x56d8);
        badges = saved;
    }
    return changed;
}

unsigned check_heroes(const Page& p) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    if (p.field(0x138) != 2 || p.ptr(0x30d0) > 44) return 0;
    for (unsigned i = 0; i < p.ptr(0x30d0); ++i) {
        const auto hero = p.field(0x3020 + 4 * i);
        if (hero < 7 || hero > 44 || !(call(c, 0x370850, world, hero) & 1)) continue;
        if (call(c, 0x33a9b0, world, hero) & 1) continue;
        call(c, 0x33a930, world, hero, 1);
        ++changed;
    }
    if (changed) p.draw(0x2fb0);
    return changed;
}

unsigned check_classes(const Page& p) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    const auto who = p.field(0x310c);
    // The grid includes silhouettes. State 2 is a class this character can use.
    if (p.field(0x138) != 1 || !who || who > 6 || p.ptr(0x3010) > 44) return 0;
    for (unsigned i = 0; i < p.ptr(0x3010); ++i) {
        const auto id = read<uint16_t>(page + 0x2fb8 + 2 * i);
        if (!id || id == 35 || id == 36 || id >= 64 || !(call(c, 0x337f90, world, who, id) & 1)) continue;
        uint64_t cls[4]{};
        const auto obj = reinterpret_cast<uintptr_t>(cls);
        call(c, 0x65f130, obj, world, id);
        const auto state = call(c, 0x660120, obj, who);
        call(c, 0x65f180, obj);
        if (state != 2) continue;
        call(c, 0x337f10, world, who, id, 0);
        ++changed;
    }
    if (changed) p.draw(0x1d18);
    return changed;
}

unsigned check_clothing(const Page& p) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    // The game's own row handler checks ownership and ignores the base outfit.
    const auto who = p.field(0x1748);
    if (p.field(0x3c) || !who || who > 44 || p.ptr(0x1338) > 256) return 0;
    for (unsigned i = 0; i < p.ptr(0x1338); ++i)
        changed += call(c, 0xa9db20, page, who, i) & 1;
    if (changed) p.draw(0xa28);
    return changed;
}

unsigned check_accessories(const Page& p) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    const auto begin = p.ptr(0x3460), end = p.ptr(0x3468);
    if (p.field(0x342c) != 2 || !valid_list(begin, end, 8, 16384) ||
        !nxrt::mem::is_mapped(begin, end - begin)) return 0;
    for (auto a = begin; a < end; a += 8) {
        const auto handle = read<uint64_t>(a);
        if (!handle || !nxrt::mem::is_mapped(handle, 15)) continue;
        uint64_t item[5]{};
        const auto obj = reinterpret_cast<uintptr_t>(item);
        call(c, 0x661e00, obj, world);
        if (!(call(c, 0x661eb0, obj, handle) & 1)) continue;
        // The Items setter clears only the new flag, independent of favorites and equipment.
        if (!(call(c, 0x6637f0, obj) & 1)) continue;
        call(c, 0x663810, obj, 0);
        ++changed;
    }
    if (changed) p.draw(0x1ef8);
    return changed;
}

unsigned check_gems(const Page& p) {
    auto [c, page, world] = p;
    if (p.field(0x60) != 2) return 0;
    const auto changed = check_gem_rows(reinterpret_cast<const uint8_t*>(page + 0x2218),
        [&](unsigned id) { return call(c, 0x33aa90, world, id) & 1; },
        [&](unsigned id) { call(c, 0x33aa10, world, id, 1); });
    if (changed) p.draw(0x1b08);
    return changed;
}

unsigned check_skills(const Page& p) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    const auto who = p.field(0x1dc), group = p.field(0x1e8);
    if (p.field(0x1e4) != 2 || !who || who > 44 || group < 1 || group > 4 || p.ptr(0x46f8) > 256) return 0;
    for (unsigned i = 0; i < p.ptr(0x46f8); ++i) {
        const auto entry = page + 0x32f8 + 20 * i;
        if (!read<uint16_t>(entry)) continue;
        uint64_t skill[5]{};
        const auto obj = reinterpret_cast<uintptr_t>(skill);
        call(c, 0x72f410, obj, world, entry);
        const bool unread = call(c, 0x72f9f0, obj, who) & 1;
        call(c, 0x72f480, obj);
        if (!unread) continue;
        call(c, 0xb6a370, page, entry, who, 0);
        ++changed;
    }
    constexpr unsigned offsets[] = {0xc48, 0xc48, 0x15b8, 0x1e00};
    if (changed) p.draw(offsets[group - 1]);
    return changed;
}

// These two lists own their row handlers. Confirm the list still belongs to this world.
template<bool IsTips> unsigned check_system(const Page& p) {
    auto [c, page, world] = p;
    const auto list = p.ptr(IsTips ? 0x790 : 0x868);
    constexpr unsigned owner = IsTips ? 0x6d8 : 0x758;
    if (!list || !nxrt::mem::is_mapped(list, owner + 8) || read<uint64_t>(list + owner) != world) return 0;
    unsigned changed;
    if constexpr (IsTips) {
        const auto entries = reinterpret_cast<const uint8_t*>(page + 0x1388);
        changed = check_tips(entries,
            [&](unsigned id) { return call(c, kTipState, world, call(c, kTipIndex, id)); },
            [&](unsigned id) { call(c, kReadTip, list, 0, id); });
    } else {
        changed = check_drills(
            [&](unsigned i) { return call(c, kDrillKnown, world, i) & 1; },
            [&](unsigned i) { return call(c, kDrillRead, world, i) & 1; },
            [&](unsigned i) { call(c, kReadDrill, list, 0, i); });
    }
    call(c, kDraw, list);
    return changed;
}

// Page show and input callbacks, minimum readable extent, and MNU_InputPad row and key.
// Class and Heroes share a page. R3 leaves ZR and the global hold-X-to-close action alone.
Menu tips{0xaca1c0, 0xacbd70, 0x1388 + kTipCount * kTipStride, {"tips", check_system<true>, 38, 0xc748e504}};
Menu drills{0xb8ffd0, 0xb93c30, 0x2554, {"drills", check_system<false>, 34, 0x26b96edd}};
Menu classes{0x9eb0d0, 0x9eda20, 0x3240, {"classes", check_classes, 12, 0x32948a53, kR3},
             {"heroes", check_heroes, 69, 0xfe9a2283}};
Menu accessories{0x98a370, 0x98f840, 0x3470, {"accessories", check_accessories, 8, 0x5d9944fd}};
Menu gems{0xace4f0, 0xad17d0, 0x23a8, {"gems", check_gems, 41, 0x0c1e6563}};
Menu arts{0xa821d0, 0xa84e30, 0x6359, {"arts", check_arts, 21, 0x857fc591}};
Menu skills{0xb671e0, 0xb6d690, 0x4700, {"skills", check_skills, 11, 0xb81d9e0c}};
Menu clothing{0xa9b3d0, 0xa9dff0, 0x174c, {"outfits", check_clothing, 32, 0x0b8dc905}};
Menu affinity{0xb300a0, 0xb38c40, 0x181a, {"affinity entries", check_affinity, 49, 0x0d256f29, kR3}};

template<Menu& menu> void event(Ctx* c) {
    const auto page = read<uint64_t>(c->x[0] + 0x18), e = c->x[1];
    const auto row = e ? read<uint16_t>(e) : 0;
    const auto& guide = row == menu.guide.row ? menu.guide : menu.alternate;
    if (!e || !guide.enabled || row != guide.row || !page ||
        read<uint32_t>(e + 4) != kAction || (read<uint8_t>(e + 8) & 4) ||
        !nxrt::mem::is_mapped(page, menu.page_size) ||
        (&menu == &classes && !matches_picker(row, read<uint32_t>(page + 0x323c), read<uint32_t>(page + 0x138))) ||
        (&menu == &drills && read<uint32_t>(page + 0x2550) != 0)) {
        menu.original_event(c);
        return;
    }
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    if (&menu == &classes) {
        const auto list = read<uint64_t>(page + (row == 12 ? 0x1d18 : 0x2fb0));
        const unsigned modal = row == 12 ? 0x1b30 : 0x11d8;
        if (!list || !nxrt::mem::is_mapped(list, modal + 0x20) || (call(c, 0x819230, list + modal) & 1)) {
            std::memcpy(c, &saved, sizeof saved);
            menu.original_event(c);
            return;
        }
    }
    if (const auto world = call(c, kWorld, page)) {
        const unsigned changed = guide.check({c, page, world});
        NXLOG_I("xc3", "Mark All as Checked: %u %s", changed, guide.name);
        call(c, kSound, world);
    }
    std::memcpy(c, &saved, sizeof saved);
    c->x[0] = 1;
}

template<Menu& menu> void install_menu(std::initializer_list<uint64_t> required) {
    for (auto fn : required) {
        if (!nxrt::fn_lookup(base + fn)) {
            NXLOG_W("xc3", "Mark All as Checked: missing function for %s", menu.guide.name);
            return;
        }
    }
    menu.original_show = nxrt::fn_lookup(base + menu.show);
    menu.original_event = nxrt::fn_lookup(base + menu.event);
    if (!menu.original_show || !menu.original_event) return;
    nxrt::fn_register(base + menu.show, show<menu>);
    nxrt::fn_register(base + menu.event, event<menu>);
}
}  // namespace

void install(uint64_t main_base) {
    base = main_base;
    for (auto fn : {kWorld, kTables, kDraw, kSound}) {
        if (!nxrt::fn_lookup(base + fn)) {
            NXLOG_W("xc3", "Mark All as Checked: a game function is missing");
            return;
        }
    }
    install_menu<tips>({kTipIndex, kTipState, kReadTip});
    install_menu<drills>({kDrillKnown, kDrillRead, kReadDrill});
    install_menu<classes>({0x819230, 0x337f90, 0x65f130, 0x660120, 0x65f180, 0x337f10, 0x370850, 0x33a9b0, 0x33a930});
    install_menu<clothing>({0xa9db20});
    install_menu<gems>({0x33aa90, 0x33aa10});
    install_menu<skills>({0x72f410, 0x72f9f0, 0x72f480, 0xb6a370});
    install_menu<arts>({0x819230, 0x8af3a0, 0x33a5a0, 0x338510, 0x338340});
    install_menu<accessories>({0x661e00, 0x661eb0, 0x6637f0, 0x663810});
    install_menu<affinity>({0x31cd10, 0x312090, 0x3120a0, 0x7399c0, 0x739a20, 0x337790, 0x337710,
                            0x3382e0, 0x7049c0, 0x704a60, 0xe1c7f0, 0x364930, 0x704bc0, 0x704a10, 0x338260});
}
}  // namespace xc3::mark_checked
