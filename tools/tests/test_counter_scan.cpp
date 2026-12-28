// SPDX-License-Identifier: GPL-3.0-or-later
// Use real NVN records with a test allocator and in-memory handles.
#include "nvn_counter_scan.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>

namespace nxrt::nvn::be {
void CmdBytes::reserve(size_t n) {
    ptr = static_cast<uint8_t*>(std::realloc(ptr, n));
    assert(ptr);
    cap = n;
}
void CmdBytes::release() { std::free(ptr); }
void cmdmem_charge(CommandBuffer*, Op, uint32_t) { std::abort(); }
Ref<CmdList> handle_lookup(uint64_t h) { return Ref<CmdList>::share(reinterpret_cast<CmdList*>(h)); }
}  // namespace nxrt::nvn::be

using namespace nxrt::nvn::be;
using namespace nxrt::nvn::be::gpu;

int main() {
    constexpr uint32_t gen = NVN_COUNTER_TYPE_PRIMITIVES_GENERATED;
    constexpr uint32_t written = NVN_COUNTER_TYPE_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN;
    auto scan = [](const CmdList& l, uint32_t type) {
        CounterScan state{type, false, false};
        state.list(RecordReader(l), 0);
        return state;
    };
    CmdList direct;
    direct.emit(Op::DrawArrays, P_DrawArrays{});
    assert(!scan(direct, gen).needs_query());
    direct.emit(Op::DrawIndirect, P_DrawIndirect{});
    assert(scan(direct, gen).needs_query());
    assert(!scan(direct, written).needs_query());

    CmdList child, sibling, parent;
    child.emit(Op::ResetCounter, P_Counter{gen});
    sibling.emit(Op::ResumeXfb, uint64_t{});
    sibling.emit(Op::DrawXfb, P_DrawXfb{});
    sibling.emit(Op::ReportCounter, P_Counter{written});
    const uint64_t ids[] = {reinterpret_cast<uint64_t>(&child), reinterpret_cast<uint64_t>(&sibling)};
    parent.emit(Op::CallCommands, P_CallCommands{2}, ids, sizeof ids);
    parent.emit(Op::PauseXfb, uint64_t{});
    parent.emit(Op::ReportCounter, P_Counter{gen});
    assert(scan(parent, gen).closed && !scan(parent, gen).stream);
    assert(scan(parent, written).stream);
    RecordReader reset(child), call(parent);
    assert(reset.next() && call.next());
    CounterCaller resume{call, 1, nullptr};
    CounterScan nested{gen, false, false};
    nested.remaining(reset, 1, &resume, {}, 0);
    assert(nested.closed && nested.stream && nested.indirect && !nested.feedback);

    Program gs;
    gs.stage[NVN_SHADER_STAGE_GEOMETRY] = reinterpret_cast<const ShaderInfo*>(&gs);
    Ref<CmdList> next(new CmdList);
    next->emit(Op::BindProgram, P_BindProgram{&gs, NVN_SHADER_STAGE_GEOMETRY_BIT});
    next->emit(Op::DrawElements, P_DrawElements{});
    next->emit(Op::ReportCounter, P_Counter{gen});
    next->emit(Op::BeginXfb, uint64_t{});
    next->emit(Op::DrawArrays, P_DrawArrays{});
    CounterScan later{gen, false, false};
    later.remaining(reset, 0, nullptr, {next}, 0);
    assert(later.closed && later.gs_draw && !later.plain_draw && !later.stream && later.needs_query());
    assert(scan(*next, written).stream);
    CmdList repeated;
    repeated.emit(Op::BeginXfb, uint64_t{});
    repeated.emit(Op::ResetCounter, P_Counter{written});
    repeated.emit(Op::DrawArrays, P_DrawArrays{});
    assert(!scan(repeated, written).needs_query());
    assert(scan(repeated, gen).stream);

    // A stream draw proves the answer for both adjacent resets. A later
    // boundary for just one of them must not affect the other one.
    CmdList pair;
    pair.emit(Op::ResetCounter, P_Counter{gen});
    pair.emit(Op::ResetCounter, P_Counter{written});
    pair.emit(Op::BeginXfb, P_Counter{});
    for (int i = 0; i < 4096; ++i) pair.emit_empty(Op::Nop);
    pair.emit(Op::DrawTexture, P_DrawTexture{});
    auto hinted = [&](bool generated) {
        RecordReader reset_at(pair);
        assert(reset_at.next());
        if (!generated) assert(reset_at.next());
        return CounterScan::stream_draw(pair, reset_at, generated);
    };
    assert(!hinted(true) && !hinted(false));
    pair.emit(Op::PauseXfb, P_Counter{});
    pair.emit(Op::DrawElements, P_DrawElements{});
    assert(!hinted(true) && !hinted(false));
    pair.emit(Op::ResumeXfb, P_Counter{});
    pair.emit(Op::DrawArrays, P_DrawArrays{});
    pair.emit(Op::EndXfb, P_Counter{});
    assert(hinted(true) && hinted(false));
    pair.emit(Op::ReportCounter, P_Counter{gen});
    assert(!hinted(true) && hinted(false));
    pair.emit(Op::CallCommands, P_CallCommands{2}, ids, sizeof ids);
    assert(!hinted(false));

    pair.reset();
    pair.emit(Op::ResetCounter, P_Counter{gen});
    pair.emit(Op::ResetCounter, P_Counter{written});
    pair.emit(Op::ReportCounter, P_Counter{written});
    pair.emit(Op::BeginXfb, P_Counter{});
    pair.emit(Op::DrawIndirect, P_DrawIndirect{});
    assert(hinted(true) && !hinted(false));
    pair.emit(Op::ResetCounter, P_Counter{gen});
    assert(!hinted(true));
    pair.emit(Op::DrawXfb, P_DrawXfb{});
    // The reset is inside feedback. Only the full scan knows its incoming state.
    RecordReader resumed(pair);
    for (int i = 0; i < 6; ++i) assert(resumed.next());
    assert(!CounterScan::stream_draw(pair, resumed, true));
    CounterScan fallback{gen, true, false};
    fallback.list(resumed, 0);
    assert(fallback.needs_query() && fallback.stream);
}
