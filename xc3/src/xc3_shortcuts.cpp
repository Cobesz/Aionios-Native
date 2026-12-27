// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_shortcuts: a key or a spare pad button for each thing the shortcuts under ZL can do (F1 menu, Key bindings, "Shortcuts").
//
// The game's shortcuts are a page of the field's menus (4 places, chosen from a table of 24 rows, 18 in Future Redeemed). It is updated 30
// times a second whether it shows or not. A press of ours takes the way a press there takes, minus the page: the same question whether a
// menu may open now, the same two about the row (known yet, usable here), the same sound if not, and the same step that opens it. So a page
// the story has not given yet, or one that is closed in a fight, stays as it is under ZL.
// Nothing here needs a lifter site: the update is called through a table and is wrapped in it.
#include "xc3_shortcuts.h"

#include <chrono>
#include <cstring>
#include <iterator>

#include "nxrt/abi.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/play.h"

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
constexpr uint32_t kMainTable = 0x12a, kRedeemedTable = 0x1ff;
constexpr uint32_t kMainRows = 24, kRedeemedRows = 18;

uint64_t g_base = 0;
nxrt::GuestFn g_update = nullptr;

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

// False: no menu can open at the moment.
bool open(Ctx* c, uint64_t page, const Page& p) {
    const char* name = nxrt::play::act_info(p.act).name;
    uint64_t world = call(c, kWorld, page);
    const bool showing = rd<uint8_t>(page + 0xb42) == 1;
    if (!world || rd<int32_t>(page + 0xb28) > 0 || !(call(c, kMayOpen, world, 1, showing, 1) & 1)) return false;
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
        return true;
    }
    if (showing && (call(c, kCloses, where, id) & 1)) call(c, kClose, page);
    wr<uint32_t>(page + 0xb28, id);             // what 0x7100b65250 does with a press on the page
    wr<uint32_t>(page + 0xb2c, 0);
    wr<uint64_t>(page + 0x48, at(kOpenStep));
    wr<uint64_t>(page + 0x50, 0);
    wr<uint64_t>(page + 0x38, page);
    wr<uint64_t>(page + 0x40, at(kStepCall));
    NXLOG_I("xc3", "shortcut %s", name);
    return true;
}

void update(Ctx* c) {
    const uint64_t page = c->x[0];
    g_update(c);
    // Pressed in the middle of a jump, say: it waits a moment for the first time a menu can open.
    static const Page* waiting = nullptr;
    static int64_t until = 0;
    if (!page) return;
    if (const Page* p = pressed()) { waiting = p; until = ms() + 1000; }
    if (!waiting) return;
    Ctx saved;
    std::memcpy(&saved, c, sizeof saved);
    const bool done = open(c, page, *waiting);
    std::memcpy(c, &saved, sizeof saved);
    if (!done && ms() < until) return;
    if (!done) NXLOG_I("xc3", "shortcut %s: no menu can open now", nxrt::play::act_info(waiting->act).name);
    waiting = nullptr;
}
}  // namespace

void install(uint64_t main_base) {
    g_base = main_base;
    g_update = nxrt::fn_lookup(at(kUpdate));
    if (g_update) nxrt::fn_register(at(kUpdate), update);
    else NXLOG_W("xc3", "shortcuts: no function at 0x%llx", static_cast<unsigned long long>(kUpdate));
}
}  // namespace xc3::shortcuts
