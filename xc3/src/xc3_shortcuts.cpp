// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_shortcuts: a key or a spare pad button for each thing the shortcuts under ZL can do (F1 menu, Key bindings, "Shortcuts").
//
// The game's shortcuts are a page of the field's menus (4 places, chosen from a table of 24 rows, 18 in Future Redeemed). While no menu is open
// it is updated 30 times a second, whether it shows or not. A press of ours takes the way a press there takes, minus the page: the same question
// whether a menu may open now, the same two about the row (known yet, usable here), the same sound if not, and the same step that opens it. So a
// page the story has not given yet, or one that is closed in a fight, stays as it is under ZL.
// With a menu open, the menu's own step notices the press. B leaves the old page normally and answers questions with No.
// Before the field resumes, ask the menu controller to open the next eligible page. The same shortcut closes its own page.
// The main menu and the System page open their own rows as a press of A does: nothing closes and loads again for those (#57).
// The quest route and any switch the controller cannot take here still go through the field's shortcuts page.
// Nothing here needs a lifter site: both steps are called through a table and are wrapped in it.
#include "xc3_shortcuts.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <iterator>

#include "nxrt/abi.h"
#include "nxrt/dispatch.h"
#include "nxrt/frame_limiter.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/play.h"
#include "xc3_mark_checked.h"

namespace xc3::shortcuts {
namespace {
constexpr uint64_t kUpdate   = 0x7100b64e40ull;   // (page, time)
constexpr uint64_t kWorld    = 0x71009f5460ull;   // (page): the world
constexpr uint64_t kMayOpen  = 0x7100e2f060ull;   // (world, 1, the shortcuts are open, 1): bit 0
constexpr uint64_t kRedeemed = 0x7100660c30ull;   // (world): bit 0
constexpr uint64_t kTables   = 0x7100356d50ull;   // (world)
constexpr uint64_t kTable    = 0x710031cd10ull;   // (tables, number)
constexpr uint64_t kRow      = 0x7100e1c7f0ull;   // (table + 0x18, id)
constexpr uint64_t kUsable   = 0x710066bb90ull;   // (&world, id): known and usable here, bit 0
constexpr uint64_t kCloses   = 0x710066bd80ull;   // (&world, id): the shortcuts close first, bit 0
constexpr uint64_t kClose    = 0x7100b650a0ull;   // (page)
constexpr uint64_t kNoSound  = 0x710073d660ull;   // (world)
constexpr uint64_t kOpenStep = 0x7100b65160ull, kStepCall = 0x7100b657f0ull;      // the page's next step, and what calls such a step
constexpr uint64_t kOpenMenu = 0x7100635a90ull; // (world, command, a, b) from the menu entry step
constexpr uint64_t kMenuStep = 0x7100e2f810ull, kMenuWorld = 0x7100e1cef0ull;     // (menu): is it gone yet, 30 times a second; its world
constexpr uint64_t kFieldFlags = 0x7100f93220ull;               // (&world): +0xe8, what the field is busy with
constexpr uint32_t kMenuFlag = 0x2000;                          // there: the main menu or a page of it is open
constexpr uint32_t kOtherFlags = 0x02000d00 | 0x8058;           // there: things that keep a menu closed (0x7100e2f060)
// The two menus that open other pages. A page of theirs is made on top while they stay loaded.
constexpr uint64_t kSystemUpdate = 0x7100abde00ull, kSystemPress = 0x7100abe7b0ull, kSystemClass = 0x7101a7acc8ull;   // its methods
constexpr uint64_t kMainUpdate   = 0x7100abbea0ull, kMainPress   = 0x7100abcc00ull, kMainClass   = 0x7101a7aaa0ull;   // (page, event)
constexpr uint64_t kRowOpens     = 0x7100aba100ull;             // (row of the page): the id of what it opens
constexpr uint64_t kSetCursor    = 0x710082f740ull;             // (list, place, 0): bit 0
constexpr uint32_t kPressA       = 0x6b0735f2, kSystemRow = 0x19d6f983;
constexpr int kHostMs = 100;                                    // updated within that: it is the page in front
constexpr int kPressMs = 60, kPressEveryMs = 170, kCloseMs = 6000, kWaitMs = 1000;
constexpr uint32_t kMainTable = 0x12a, kRedeemedTable = 0x1ff;
constexpr uint32_t kMainRows = 24, kRedeemedRows = 18;

uint64_t g_base = 0;
std::atomic<int64_t> g_b_until{0};           // B is down until then (presses_b)
nxrt::GuestFn g_update = nullptr, g_menu_step = nullptr;

uint64_t at(uint64_t guest) { return g_base + (guest - 0x7100000000ull); }
uint8_t* ptr(uint64_t a) { return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(a)); }
template <class T> T rd(uint64_t a) { T v; std::memcpy(&v, ptr(a), sizeof v); return v; }
template <class T> void wr(uint64_t a, T v) { std::memcpy(ptr(a), &v, sizeof v); }
int64_t ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

uint64_t call(Ctx* c, uint64_t fn, uint64_t a = 0, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0) {
    c->x[0] = a; c->x[1] = b; c->x[2] = d; c->x[3] = e;
    nxrt::dispatch_call(c, at(fn));
    return c->x[0];
}

// The page pressed since the last update, or null. What was pressed while nothing asked (a loading screen) is forgotten.
const Page* pressed() {
    static uint64_t seen[std::size(kPages)] = {};
    static int64_t last = 0;
    const int64_t now = ms();
    const bool fresh = now - last < 500;
    last = now;
    const Page* p = nullptr;
    for (size_t i = 0; i < std::size(kPages); ++i) {
        const uint64_t n = nxrt::play::act_activations(static_cast<int>(kPages[i].act));
        if (n != seen[i] && fresh) p = &kPages[i];
        seen[i] = n;
    }
    return p;
}

uint32_t field_flags(Ctx* c, uint64_t world) {
    const uint64_t f = world ? call(c, kFieldFlags, reinterpret_cast<uintptr_t>(&world)) : 0;
    return f ? rd<uint32_t>(f + 0xe8) : 0;
}

// The page's row in the game's table if it can be used here, else 0 and the game's error sound.
uint32_t usable_row(Ctx* c, uint64_t world, const Page& p) {
    const char* name = nxrt::play::act_info(p.act).name;
    const bool redeemed = call(c, kRedeemed, world) & 1;
    const uint64_t table = call(c, kTable, call(c, kTables, world), redeemed ? kRedeemedTable : kMainTable);
    uint32_t id = 0;
    for (uint32_t i = 1; table && !id && i <= (redeemed ? kRedeemedRows : kMainRows); ++i) {
        const uint64_t row = call(c, kRow, table + 0x18, i);
        if (row && rd<uint32_t>(row + 0xe) == p.command) id = i;
    }
    const uint64_t where = reinterpret_cast<uintptr_t>(&world);
    if (!id || !(call(c, kUsable, where, id) & 1)) {
        NXLOG_I("xc3", "shortcut %s: %s", name, id ? "not usable now" : "not in this story");
        call(c, kNoSound, world);
        return 0;
    }
    return id;
}

// False: no menu can open at the moment.
bool open(Ctx* c, uint64_t world, uint64_t page, const Page& p, bool* opened) {
    const bool showing = rd<uint8_t>(page + 0xb42) == 1;
    if (!world || rd<int32_t>(page + 0xb28) > 0 || !(call(c, kMayOpen, world, 1, showing, 1) & 1)) return false;
    const uint32_t id = usable_row(c, world, p);
    if (!id) return true;
    const uint64_t where = reinterpret_cast<uintptr_t>(&world);
    if (showing && (call(c, kCloses, where, id) & 1)) call(c, kClose, page);
    wr<uint32_t>(page + 0xb28, id);             // what 0x7100b65250 does with a press on the page
    wr<uint32_t>(page + 0xb2c, 0);
    wr<uint64_t>(page + 0x48, at(kOpenStep));
    wr<uint64_t>(page + 0x50, 0);
    wr<uint64_t>(page + 0x38, page);
    wr<uint64_t>(page + 0x40, at(kStepCall));
    NXLOG_I("xc3", "shortcut %s", nxrt::play::act_info(p.act).name);
    *opened = true;
    return true;
}

void hold(bool on) { nxrt::set_menu_transition(on); }       // the last picture stays up

// What a press waits for. Pressed in the middle of a jump, say: a moment for the first time a menu can open.
struct {
    const Page* page = nullptr;         // to open; null while `closing`: only close
    bool closing = false;
    int64_t until = 0, next_b = 0;
    const Page* shown = nullptr;        // opened by a press of ours, with `shown_seen` once its menu was there; null when that is gone
    bool shown_seen = false;
    int64_t shown_at = 0;
    unsigned transition = 0;
} g_want;

// The main menu or the System page, the last time one took buttons.
struct {
    int64_t at = 0;                     // 0: none since the menu opened
    uint32_t row = 0;                   // what is under its cursor: the page in front once it takes no buttons
} g_host;

const Page* page_of(uint32_t row) {
    for (const Page& p : kPages) if (row && p.row == row) return &p;
    return nullptr;
}

// `page`: the shortcuts page, 0 from the open menu's step.
void step(Ctx* c, uint64_t world, uint64_t page, const Page* press) {
    auto& w = g_want;
    const int64_t now = ms();
    const uint32_t flags = field_flags(c, world);
    const bool menu = flags & kMenuFlag;
    if (menu) w.shown_seen = true;
    else if (w.shown && (w.shown_seen || now - w.shown_at > 3000)) w.shown = nullptr;
    if (press) {
        const char* name = nxrt::play::act_info(press->act).name;
        const bool host = menu && now - g_host.at < kHostMs;
        if (menu && g_host.at && !host) w.shown = page_of(g_host.row);      // opened from there, by hand or by us
        w.page = press;
        w.closing = false;
        w.until = now + kWaitMs;
        if (menu && (flags & kOtherFlags)) {
            NXLOG_I("xc3", "shortcut %s: this menu stays (flags %x)", name, flags);
            w.page = nullptr;
        } else if (menu && press == w.shown) {
            NXLOG_I("xc3", "shortcut %s: closes its page", name);
            w.page = nullptr;
            w.closing = true;
        } else if (menu) {
            if (usable_row(c, world, *press)) w.closing = true;
            else w.page = nullptr;
        }
        if (w.closing) { w.until = now + kCloseMs; w.next_b = host && w.page ? now + kHostMs : now; }
        if (menu) {
            w.transition = 0;
            hold(w.closing && w.page && !host && w.page->act != nxrt::play::Act::ShowQuestRoute);
        }
    }
    if (w.closing) {
        if (menu && now < w.until) {
            if (now >= w.next_b) {
                g_b_until = now + kPressMs;
                w.next_b = now + kPressEveryMs;
                if (w.page && w.page->act != nxrt::play::Act::ShowQuestRoute) hold(true);
            }
            return;
        }
        w.closing = false;
        hold(false);
        g_b_until = 0;                          // up again before the field listens: B jumps there
        if (menu) NXLOG_I("xc3", "shortcut: the open menu did not close");
        if (now >= w.until) w.page = nullptr;
        w.until = now + kWaitMs;
    }
    if (!w.page || menu || !page) return;
    bool opened = false;
    const bool done = open(c, world, page, *w.page, &opened);
    if (!done && now < w.until) return;
    if (!done) NXLOG_I("xc3", "shortcut %s: no menu can open now", nxrt::play::act_info(w.page->act).name);
    if (opened) { w.shown = w.page; w.shown_seen = false; w.shown_at = now; }
    w.page = nullptr;
}

void run(Ctx* c, uint64_t world_of, uint64_t object, uint64_t page) {
    const Page* press = pressed();
    if (!press && !g_want.page && !g_want.closing && !g_want.shown) return;
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    if (const uint64_t world = call(c, world_of, object)) step(c, world, page, press);
    std::memcpy(c, &saved, sizeof saved);
}

void update(Ctx* c) {
    const uint64_t page = c->x[0];
    g_update(c);
    if (page) run(c, kWorld, page, page);
}

// Keep the field's menu state alive between pages. The old page has finished
// its normal close, so no modal or page can still own the menu controller.
void next_page(Ctx* c, uint64_t menu) {
    auto& w = g_want;
    if (!(c->x[0] & 1) || !w.closing || !w.page || ms() >= w.until) return;
    if (w.page->act == nxrt::play::Act::ShowQuestRoute) return;
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    const uint64_t world = call(c, kMenuWorld, menu);
    const uint32_t flags = world ? field_flags(c, world) : 0;
    if ((flags & (kMenuFlag | kOtherFlags)) == kMenuFlag &&
        (call(c, kMayOpen, world, 1, 1, 1) & 1) && usable_row(c, world, *w.page)) {
        g_b_until = 0;
        call(c, kOpenMenu, world, w.page->command, 0, 0);
        NXLOG_I("xc3", "shortcut %s: switched in menu", nxrt::play::act_info(w.page->act).name);
        w.shown = w.page;
        w.shown_seen = true;
        w.page = nullptr;
        w.closing = false;
        // Until the destination draws its background, the field camera is
        // still visible underneath. Keep the outgoing picture during those
        // first five 30 Hz menu steps. Always expire if the menu stops.
        w.transition = 5;
        hold(true);
        saved.x[0] = 0;
    } else {
        hold(false);
    }
    std::memcpy(c, &saved, sizeof saved);
}

// The rows of the menu in front: the list on the screen and, for a place in it, the page's row (0: none).
struct Host {
    uint64_t page, list, press;
    bool system;
    uint64_t row(Ctx* c, uint32_t place) const {
        const uint64_t set = rd<uint64_t>(page + 0x50) ? rd<uint64_t>(page + 0x50) : rd<uint64_t>(page + 0x40);
        if (!set) return 0;
        const uint64_t first = rd<uint64_t>(set + 8), end = rd<uint64_t>(set + 0x10);
        const uint64_t entry = method(c, 0x10, place);
        if (!entry || rd<uint8_t>(entry + 0x36) != 1) return 0;     // grey
        const int32_t n = system ? rd<int32_t>(entry + 0x38) : rd<uint16_t>(page + 0x1228 + 2 * place);
        const uint64_t row = first + 0x28 * static_cast<int64_t>(n);
        return n >= 0 && row < end ? row : 0;
    }
    uint64_t method(Ctx* c, uint32_t slot, uint64_t a = 0) const {
        c->x[0] = list; c->x[1] = a;
        nxrt::dispatch_call(c, rd<uint64_t>(rd<uint64_t>(list) + slot));
        return c->x[0];
    }
};

void host_page(Ctx* c, const Host& h) {
    auto& w = g_want;
    const int64_t now = ms();
    const uint32_t count = rd<uint32_t>(h.list + 0x20), cursor = rd<uint32_t>(h.list + 0x14);
    if (!count || count > 32) return;
    const uint64_t here = cursor < count ? h.row(c, cursor) : 0;
    g_host.at = now;
    g_host.row = here ? static_cast<uint32_t>(call(c, kRowOpens, here)) : 0;
    w.shown = h.system ? page_of(kSystemRow) : nullptr;
    w.shown_seen = true;
    if (!w.closing || !w.page) return;
    if (h.system && w.page == w.shown) {        // back at the page asked for
        w.page = nullptr;
        w.closing = false;
        g_b_until = 0;
        w.transition = 5;
        return;
    }
    for (uint32_t i = 0; w.page->row && i < count; ++i) {
        const uint64_t row = h.row(c, i);
        if (!row || static_cast<uint32_t>(call(c, kRowOpens, row)) != w.page->row) continue;
        if (i != cursor) call(c, kSetCursor, h.list, i, 0);
        if (rd<uint32_t>(h.list + 0x14) != i) break;
        g_b_until = 0;
        struct { uint16_t row = 0, zero = 0; uint32_t action = kPressA; uint64_t flags = 0, more = 0; } event;
        call(c, h.press, h.page, reinterpret_cast<uintptr_t>(&event));
        NXLOG_I("xc3", "shortcut %s: opened from the %s", nxrt::play::act_info(w.page->act).name, h.system ? "System page" : "main menu");
        g_host.row = w.page->row;
        w.shown = w.page;
        w.page = nullptr;
        w.closing = false;
        // Back from another page the main menu is still drawing its party: past that too, if the picture is held.
        w.transition = h.system ? 5 : 15;
        return;
    }
    w.next_b = now;                             // not one of its rows
}

nxrt::GuestFn g_system_update = nullptr, g_main_update = nullptr;

template <bool kSystem> void host_update(Ctx* c) {
    const uint64_t page = c->x[0];
    (kSystem ? g_system_update : g_main_update)(c);
    if (!page || rd<uint64_t>(page) != at(kSystem ? kSystemClass : kMainClass)) return;
    // It takes buttons while its listener is in the list: not while it opens or closes, or with a page or a question in front.
    const uint64_t link = page + (kSystem ? 0x970 : 0xc40);
    if (rd<uint64_t>(link + 8) == link) return;
    // Nor while it is busy, or held to one row by a tutorial.
    if (kSystem ? rd<uint16_t>(page + 0x60) || rd<uint8_t>(page + 0x95c) || rd<int32_t>(page + 0x958) >= 0
                : !mark_checked::main_ready(rd<uint64_t>(page + 0x78) - g_base, rd<uint8_t>(page + 0xfece4), rd<uint32_t>(page + 0xfec50),
                                            rd<uint32_t>(page + 0xfece0)) ||
                      rd<uint8_t>(page + 0xfebf8) || rd<uint32_t>(page + 0xfebfc) || rd<int32_t>(page + 0xfece8) >= 0) {
        g_host.at = 0;
        return;
    }
    const uint64_t panel = rd<uint64_t>(page + (kSystem ? 0x950 : 0x748));
    if (!panel) return;
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    host_page(c, {page, panel + (kSystem ? 0x68 : 0), kSystem ? kSystemPress : kMainPress, kSystem});
    std::memcpy(c, &saved, sizeof saved);
}

void menu_step(Ctx* c) {
    const uint64_t menu = c->x[0];
    if (menu) run(c, kMenuWorld, menu, 0);
    g_menu_step(c);
    if (g_want.transition && ((c->x[0] & 1) || --g_want.transition == 0)) {
        g_want.transition = 0;
        hold(false);
    }
    if (c->x[0] & 1) g_host.at = 0;
    if (menu) next_page(c, menu);
}
}  // namespace

bool presses_b() { return ms() < g_b_until; }

void install(uint64_t main_base) {
    g_base = main_base;
    g_update = nxrt::fn_lookup(at(kUpdate));
    g_menu_step = nxrt::fn_lookup(at(kMenuStep));
    if (!g_update || !g_menu_step) {
        NXLOG_W("xc3", "shortcuts: a function of the game is missing");
        return;
    }
    nxrt::fn_register(at(kUpdate), update);
    nxrt::fn_register(at(kMenuStep), menu_step);
    g_system_update = nxrt::fn_lookup(at(kSystemUpdate));
    g_main_update = nxrt::fn_lookup(at(kMainUpdate));
    if (g_system_update) nxrt::fn_register(at(kSystemUpdate), host_update<true>);
    if (g_main_update) nxrt::fn_register(at(kMainUpdate), host_update<false>);
}
}  // namespace xc3::shortcuts
