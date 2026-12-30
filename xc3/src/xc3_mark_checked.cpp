// SPDX-License-Identifier: GPL-3.0-or-later
// Offer the Items page's localized "Mark All as Checked" action in other lists with unread markers.
// Only act on a press in the active menu. Use the same setters as selecting one row.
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

uint64_t call(Ctx* c, uint64_t fn, uint64_t a, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0, uint64_t f = 0) {
    c->x[0] = a; c->x[1] = b; c->x[2] = d; c->x[3] = e; c->x[4] = f;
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

// Read the same tables as the main menu's notification checks, without constructing
// or navigating other pages. Unrecognized tables leave that category alone.
uint64_t badge_table(const Page& p, unsigned number) {
    const auto tables = call(p.c, kTables, p.world);
    if (!tables || !nxrt::mem::is_mapped(tables, (number + 1) * 8)) return 0;
    const auto table = call(p.c, 0x31cd10, tables, number);
    if (!table || !nxrt::mem::is_mapped(table, 0x20)) return 0;
    const auto data = read<uint64_t>(table + 0x18);
    if (!data || !nxrt::mem::is_mapped(data, 0x30) || read<uint32_t>(data) != 0x54414442) return 0;
    return table;
}

// Only visible Collectopaedia entries qualify for the notification.
unsigned check_cards(const Page& p) {
    auto [c, page, world] = p;
    const auto nodes = badge_table(p, 0x127), people = badge_table(p, 0x102);
    if (!nodes || !people) return 0;
    const unsigned first = call(c, 0x312090, nodes), last = call(c, 0x3120a0, nodes);
    if (!first || first > last || last > 999) return 0;
    unsigned changed = 0;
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

unsigned check_hero_rows(const Page& p, uint64_t rows, uint64_t count) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    if (count > 44) return 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto hero = read<uint32_t>(rows + 4 * i);
        if (hero < 7 || hero > 44 || !(call(c, 0x370850, world, hero) & 1)) continue;
        if (call(c, 0x33a9b0, world, hero) & 1) continue;
        call(c, 0x33a930, world, hero, 1);
        ++changed;
    }
    return changed;
}

unsigned check_heroes(const Page& p) {
    if (p.field(0x138) != 2) return 0;
    const auto changed = check_hero_rows(p, p.page + 0x3020, p.ptr(0x30d0));
    if (changed) p.draw(0x2fb0);
    return changed;
}

unsigned check_class_rows(const Page& p, unsigned who, uint64_t rows, uint64_t count) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    if (count > 44) return 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto id = read<uint16_t>(rows + 2 * i);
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
    return changed;
}

unsigned check_classes(const Page& p) {
    const auto who = p.field(0x310c);
    // The grid includes silhouettes. State 2 is a class this character can use.
    if (p.field(0x138) != 1 || !who || who > 6) return 0;
    const auto changed = check_class_rows(p, who, p.page + 0x2fb8, p.ptr(0x3010));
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

unsigned check_items(const Page& p, uint64_t begin, uint64_t end) {
    auto [c, page, world] = p;
    unsigned changed = 0;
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
    return changed;
}

unsigned check_accessories(const Page& p) {
    const auto begin = p.ptr(0x3460), end = p.ptr(0x3468);
    if (p.field(0x342c) != 2 || !valid_list(begin, end, 8, 16384) ||
        !nxrt::mem::is_mapped(begin, end - begin)) return 0;
    const auto changed = check_items(p, begin, end);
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

unsigned check_skill_rows(const Page& p, unsigned who, uint64_t rows, uint64_t count) {
    auto [c, page, world] = p;
    unsigned changed = 0;
    if (count > 256) return 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto entry = rows + 20 * i;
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
    return changed;
}

unsigned check_skills(const Page& p) {
    const auto who = p.field(0x1dc), group = p.field(0x1e8);
    if (p.field(0x1e4) != 2 || !who || who > 44 || group < 1 || group > 4) return 0;
    const auto changed = check_skill_rows(p, who, p.page + 0x32f8, p.ptr(0x46f8));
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

// The quest badge covers every tab and visible Collectopaedia cards. Use the same
// unfiltered list as the badge, never the active quest, rewards or objective state.
unsigned check_log(const Page& p) {
    auto [c, page, world] = p;
    std::vector<uint64_t> entries(0xc370 / 8);
    const auto list = reinterpret_cast<uintptr_t>(entries.data());
    call(c, 0x7399c0, list, world);
    call(c, 0x739a20, list, 0);
    return check_quest_rows(reinterpret_cast<const uint8_t*>(list), read<uint64_t>(list + 0x7d0),
        [&](unsigned id) { return call(c, 0x337790, world, id) & 1; },
        [&](unsigned id) { call(c, 0x337710, world, id, 0); });
}

unsigned check_quests(const Page& p) {
    const auto panel = p.ptr(0x19c8), dialog = p.ptr(0xf600);
    if (!panel || !nxrt::mem::is_mapped(panel, 0xaa0) || (call(p.c, 0x819230, panel + 0xa80) & 1) ||
        (dialog && (!nxrt::mem::is_mapped(dialog, 0x20) || (call(p.c, 0x9f0e40, dialog) & 1)))) return 0;
    unsigned changed = check_log(p);
    changed += check_cards(p);
    if (changed) {
        p.draw(0x860);
        p.draw(0x19c8);
        p.draw(0xe98);
    }
    return changed;
}

unsigned all_system(const Page& p, bool expansion, unsigned content) {
    auto [c, page, world] = p;
    unsigned changed = check_drills(
        [&](unsigned i) { return call(c, kDrillKnown, world, i) & 1; },
        [&](unsigned i) { return call(c, kDrillRead, world, i) & 1; },
        [&](unsigned i) { call(c, 0x33a0f0, world, i, 1); });
    const auto table = badge_table(p, 0x151);
    if (!table || call(c, 0x312090, table) != 1 || call(c, 0x3120a0, table) != kTipCount) return changed;
    for (unsigned id = 1; id <= kTipCount; ++id) {
        if (!tip_available(id, content)) continue;
        const auto row = call(c, 0xe1c7f0, table + 0x18, id);
        if (!row || !nxrt::mem::is_mapped(row, 0x3c)) continue;
        const uint32_t gate = read<uint16_t>(row + (expansion ? 0x3a : 0xf));
        if (!gate || !(call(c, 0x362870, world, reinterpret_cast<uintptr_t>(&gate)) & 1)) continue;
        const auto index = call(c, kTipIndex, id) & 0xffff;
        if (call(c, kTipState, world, index) >= 2) continue;
        call(c, 0x3662d0, world, index, 2, 0);
        ++changed;
    }
    return changed;
}

// Native inventory and Arts enumerators grow a vector through the game's allocator.
struct List {
    List(const List&) = delete;
    List& operator=(const List&) = delete;
    uint64_t begin{}, end{}, capacity{}, allocator{}, world{};
    Ctx* c;
    uint64_t release{};
    uint64_t address() { return reinterpret_cast<uintptr_t>(this); }
    explicit List(const Page& p) : world(p.world), c(p.c) {
        call(c, 0x74a6b0, address());
        if (!allocator || !nxrt::mem::is_mapped(allocator, 8)) return;
        const auto vt = read<uint64_t>(allocator);
        if (!vt || !nxrt::mem::is_mapped(vt, 32)) return;
        const auto fn = read<uint64_t>(vt + 24);
        if (fn >= base && nxrt::fn_lookup(fn)) release = fn - base;
    }
    ~List() {
        if (begin && release) call(c, release, allocator, begin);
    }
    bool valid(unsigned stride) const {
        return end <= capacity && valid_list(begin, end, stride, 65536) && nxrt::mem::is_mapped(begin, end - begin);
    }
};

unsigned all_items(const Page& p) {
    List items(p);
    if (!items.release) return 0;
    call(p.c, 0x6652d0, items.address(), 8, 1);
    if (!items.valid(8)) return 0;
    return check_items(p, items.begin, items.end);
}

unsigned all_gems(const Page& p) {
    const auto owned = call(p.c, 0x356d20, p.world);
    if (!owned || !nxrt::mem::is_mapped(owned, kGemCount * 2)) return 0;
    unsigned changed = 0;
    for (unsigned id = 1; id <= kGemCount; ++id) {
        if (!read<uint16_t>(owned + 2 * (id - 1)) || (call(p.c, 0x33aa90, p.world, id) & 1)) continue;
        call(p.c, 0x33aa10, p.world, id, 1);
        ++changed;
    }
    return changed;
}

unsigned all_heroes(const Page& p) {
    uint32_t ids[48]{};
    call(p.c, 0x72c820, reinterpret_cast<uintptr_t>(ids), p.world, 8, 0);
    return check_hero_rows(p, reinterpret_cast<uintptr_t>(ids), read<uint64_t>(reinterpret_cast<uintptr_t>(ids) + 0xb0));
}

unsigned all_skills(const Page& p, unsigned who, bool expansion) {
    uint64_t rows[0x1440 / 8]{};
    const auto start = reinterpret_cast<uintptr_t>(rows);
    call(p.c, 0x72ff70, start, p.world, who, expansion ? 0 : 3, 0);
    return check_skill_rows(p, who, start, read<uint64_t>(start + 0x1400));
}

unsigned all_clothing(const Page& p, unsigned who, unsigned content) {
    auto [c, page, world] = p;
    const auto table = badge_table(p, 0x194);
    if (!table) return 0;
    const auto first = call(c, 0x312090, table), last = call(c, 0x3120a0, table);
    if (!first || last > 256) return 0;
    unsigned changed = 0;
    for (auto id = first; id <= last; ++id) {
        if (!content) {
            const auto row = call(c, 0xe1c7f0, table + 0x18, id);
            if (!row || !nxrt::mem::is_mapped(row, 0x36) || read<uint8_t>(row + 0x35)) continue;
        }
        if (call(c, 0x367370, world, id, who) != 1) continue;
        call(c, 0x367580, world, id, who, 2);
        ++changed;
    }
    return changed;
}

unsigned all_classes(const Page& p, unsigned who) {
    uint64_t rows[16]{};
    const auto start = reinterpret_cast<uintptr_t>(rows);
    const auto order = call(p.c, 0x9eac90, p.world);
    call(p.c, 0x6602b0, start, p.world, who, order);
    return check_class_rows(p, who, start, rows[11]);
}

unsigned all_arts(const Page& p, unsigned who) {
    auto [c, page, world] = p;
    const auto actor = call(c, 0x356ca0, world, who);
    if (!actor || !nxrt::mem::is_mapped(actor, 0x30db)) return 0;
    const auto cls = read<uint8_t>(actor + 0x30da);
    if (!cls) return 0;
    const bool special = cls == 22 && who != 23;
    if (!special && !(call(c, 0x660b80, world) & 1)) return 0;
    List arts(p);
    if (!arts.release) return 0;
    unsigned changed = 0;
    // Soulhacker has separate groups for its own Arts. Group 4 holds Master Arts.
    for (unsigned group : {1u, 2u, 3u, 4u}) {
        if (group != 4 && (special ? group == 1 : group != 1)) continue;
        arts.end = arts.begin;
        call(c, 0x64c3e0, world, who | (uint64_t{group} << 32), special && group != 4, arts.address());
        if (!arts.valid(16)) continue;
        for (auto r = arts.begin; r < arts.end; r += 16) {
            const auto id = read<uint16_t>(r);
            if (!id) continue;
            uint64_t obj[10]{};
            const auto ptr = reinterpret_cast<uintptr_t>(obj);
            call(c, 0x64a2b0, ptr, world, id, 0);
            uint32_t type = 0;
            call(c, 0x64b5b0, ptr, reinterpret_cast<uintptr_t>(&type));
            if (!type || (!special && ((group == 4) != (type == 2)))) continue;
            if (special && type != 2) {
                if (!(call(c, 0x33a680, world, id) & 1)) continue;
                call(c, 0x33a5a0, world, id, 0);
            } else {
                if (!(call(c, 0x3383e0, world, who, id) & 1)) continue;
                call(c, 0x338340, world, who, id, 0);
            }
            ++changed;
        }
    }
    return changed;
}

// Interlink Arts use different read flags. Resolve the character and Art keys as
// the parent badge does, and only acknowledge Arts for unlocked pairs.
unsigned all_interlink_arts(const Page& p) {
    auto [c, page, world] = p;
    const auto links = badge_table(p, 0x1aa), actors = badge_table(p, 0x36), arts = badge_table(p, 0x3d);
    if (!links || !actors || !arts) return 0;
    const auto first = call(c, 0x312090, links), last = call(c, 0x3120a0, links);
    if (!first || last > 512) return 0;
    unsigned changed = 0;
    for (auto i = first; i <= last; ++i) {
        const auto row = call(c, 0xe1c7f0, links + 0x18, i);
        if (!row || !nxrt::mem::is_mapped(row, 12) || !read<uint32_t>(row + 8)) continue;
        const auto who = call(c, 0x3120c0, actors, row + 4);
        if (!who || who > 6 || !(call(c, 0x729490, world, who) & 1)) continue;
        const auto id = call(c, 0x3120c0, arts, row + 8);
        if (!id || id > 0xffff || !(call(c, 0x3385c0, world, who, id) & 1)) continue;
        call(c, 0x338510, world, who, id, 0);
        ++changed;
    }
    return changed;
}

unsigned all_characters(const Page& p, unsigned content, bool expansion) {
    auto [c, page, world] = p;
    uint32_t actors[48]{};
    const auto start = reinterpret_cast<uintptr_t>(actors);
    call(c, 0x72c820, start, world, 0, 0);
    const auto count = read<uint64_t>(start + 0xb0);
    if (count > 44) return 0;
    // Match the unlock checks on the parent Class, Clothing and Arts badges.
    const bool classes_open = call(c, 0x3651f0, world, 0x2d) & 1;
    const bool clothing_open = call(c, 0x3651f0, world, 0x47) & 1;
    const bool arts_open = call(c, 0x3651f0, world, 6) & 1;
    unsigned changed = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto who = actors[i];
        if (!who || who > 41 || !(call(c, 0x337ec0, who, world) & 1)) continue;
        if (!expansion && classes_open) changed += all_classes(p, who);
        if (!expansion && clothing_open) changed += all_clothing(p, who, content);
        if (arts_open) changed += all_arts(p, who);
        changed += all_skills(p, who, expansion);
    }
    return changed;
}

unsigned check_global(const Page& p) {
    auto [c, page, world] = p;
    const auto dlc = call(c, 0x358070, world);
    if (!dlc || !nxrt::mem::is_mapped(dlc, 16)) return 0;
    const auto content = read<uint32_t>(dlc + 12);
    const bool expansion = call(c, 0x660c30, world) & 1;
    unsigned changed = check_log(p);
    changed += check_cards(p);
    changed += all_system(p, expansion, content);
    changed += all_items(p);
    if (expansion || (call(c, 0x660d80, world) & 1)) changed += all_gems(p);
    if (!expansion) {
        changed += all_heroes(p);
        changed += all_interlink_arts(p);
    }
    changed += all_characters(p, content, expansion);
    if (changed) p.draw(0x748);
    return changed;
}

// Page show and input callbacks, minimum readable extent, and MNU_InputPad row and key.
// Class and Heroes share a page. R3 leaves ZR and the global hold-X-to-close action alone.
Menu main_menu{0xabae20, 0xac37f0, 0xfece8, {"global", check_global, 1, 0xccc25b19}};
Menu quests{0xb49580, 0xb4d890, 0xf608, {"quests", check_quests, 13, 0x586edce3, kR3}};
Menu tips{0xaca1c0, 0xacbd70, 0x1388 + kTipCount * kTipStride, {"tips", check_system<true>, 38, 0xc748e504}};
Menu drills{0xb8ffd0, 0xb93c30, 0x2554, {"drills", check_system<false>, 34, 0x26b96edd}};
Menu classes{0x9eb0d0, 0x9eda20, 0x3240, {"classes", check_classes, 12, 0x32948a53, kR3},
             {"heroes", check_heroes, 69, 0xfe9a2283}};
Menu accessories{0x98a370, 0x98f840, 0x3470, {"accessories", check_accessories, 8, 0x5d9944fd}};
Menu gems{0xace4f0, 0xad17d0, 0x23a8, {"gems", check_gems, 41, 0x0c1e6563}};
Menu arts{0xa821d0, 0xa84e30, 0x6359, {"arts", check_arts, 21, 0x857fc591}};
Menu skills{0xb671e0, 0xb6d690, 0x4700, {"skills", check_skills, 11, 0xb81d9e0c}};
Menu clothing{0xa9b3d0, 0xa9dff0, 0x174c, {"outfits", check_clothing, 32, 0x0b8dc905}};

template<Menu& menu> void event(Ctx* c) {
    const auto page = read<uint64_t>(c->x[0] + 0x18), e = c->x[1];
    const auto row = e ? read<uint16_t>(e) : 0;
    const auto& guide = row == menu.guide.row ? menu.guide : menu.alternate;
    if (!e || !guide.enabled || row != guide.row || !page ||
        read<uint32_t>(e + 4) != kAction || (read<uint8_t>(e + 8) & 4) ||
        !nxrt::mem::is_mapped(page, menu.page_size) ||
        (&menu == &main_menu && !main_ready(read<uint64_t>(page + 0x78) - base, read<uint8_t>(page + 0xfece4),
                                            read<uint32_t>(page + 0xfec50), read<uint32_t>(page + 0xfece0))) ||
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
    install_menu<quests>({0x819230, 0x9f0e40, 0x7399c0, 0x739a20, 0x337790, 0x337710,
                          0x31cd10, 0x312090, 0x3120a0, 0x3382e0, 0x7049c0, 0x704a60, 0xe1c7f0,
                          0x364930, 0x704bc0, 0x704a10, 0x338260});
    install_menu<main_menu>({
        0x358070, 0x660c30, 0x660d80, 0x3651f0, 0x7399c0, 0x739a20, 0x337790, 0x337710,
        0x31cd10, 0x312090, 0x3120a0, 0x3382e0, 0x7049c0, 0x704a60, 0xe1c7f0,
        0x364930, 0x704bc0, 0x704a10, 0x338260, kDrillKnown, kDrillRead, 0x33a0f0,
        kTipIndex, kTipState, 0x362870, 0x3662d0, 0x74a6b0, 0x6652d0, 0x661e00, 0x661eb0,
        0x6637f0, 0x663810, 0x356d20, 0x33aa90, 0x33aa10, 0x72c820, 0x337ec0, 0x370850,
        0x33a9b0, 0x33a930, 0x9eac90, 0x6602b0, 0x337f90, 0x65f130, 0x660120, 0x65f180,
        0x337f10, 0x367370, 0x367580, 0x72ff70, 0x72f410, 0x72f9f0, 0x72f480, 0xb6a370,
        0x3120c0, 0x729490, 0x3385c0, 0x338510,
        0x356ca0, 0x660b80, 0x64c3e0, 0x64a2b0, 0x64b5b0, 0x33a680, 0x33a5a0, 0x3383e0, 0x338340});
    install_menu<tips>({kTipIndex, kTipState, kReadTip});
    install_menu<drills>({kDrillKnown, kDrillRead, kReadDrill});
    install_menu<classes>({0x819230, 0x337f90, 0x65f130, 0x660120, 0x65f180, 0x337f10, 0x370850, 0x33a9b0, 0x33a930});
    install_menu<clothing>({0xa9db20});
    install_menu<gems>({0x33aa90, 0x33aa10});
    install_menu<skills>({0x72f410, 0x72f9f0, 0x72f480, 0xb6a370});
    install_menu<arts>({0x819230, 0x8af3a0, 0x33a5a0, 0x338510, 0x338340});
    install_menu<accessories>({0x661e00, 0x661eb0, 0x6637f0, 0x663810});
}
}  // namespace xc3::mark_checked
