// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace nxrt::nvn {
// [nvn] exact_halves: two vertex shaders have to write the same half floats. Xenoblade Chronicles 3 draws grass twice, once for its depth and
// once for its colour with the depth test EQUAL, and has two shaders bend each blade in the wind, one writing the blade for either pass. The sums
// are the same and marked NoContraction. Even so Mesa's driver for AMD cards joins some of the last additions with the packHalf2x16 behind them
// (v_fma_mixlo_f16: rounded once) and leaves others as two steps (v_add_f32, v_cvt_pk_rtz_f16_f32: rounded twice), and not the same ones in both
// shaders. About once in 2,000 values the two were one step apart; then every plant of that kind failed the test along its blades and stood there
// black for one picture.
// So the bits a half has no room for are cleared before the conversion. That is what its rounding towards zero does anyway (a half too small
// for a full mantissa included), so nothing else changes, and an addition cannot be joined with it across the integer operation.
// True if the words were changed.
inline bool exact_halves(std::vector<uint32_t>& words) {
    enum : uint32_t { OpExtInstImportOp = 11, OpExtInstOp = 12, OpTypeIntOp = 21, OpTypeFloatOp = 22, OpTypeVectorOp = 23, OpConstantOp = 43, OpConstantCompositeOp = 44,
                      OpFunctionOp = 54, OpBitcastOp = 124, OpBitwiseAndOp = 199, GlslPackHalf2x16 = 58, kKept = 0xffffe000u };
    const std::vector<uint32_t>& in = words;
    if (in.size() < 5 || in[0] != 0x07230203u) return false;
    uint32_t glsl = 0, f32 = 0, i32 = 0, vec2 = 0, ivec2 = 0;
    size_t code = 0, packs = 0;                             // code: the first function
    std::map<uint32_t, uint32_t> pairs;                     // the vectors of two, by what they hold
    for (size_t i = 5; i < in.size();) {
        const uint32_t len = in[i] >> 16, op = in[i] & 0xffffu;
        if (!len || len > in.size() - i) return false;
        const uint32_t* w = &in[i];
        if (op == OpExtInstImportOp && len >= 6 && std::memcmp(w + 2, "GLSL.std.450", 13) == 0) glsl = w[1];
        else if (op == OpTypeIntOp && len == 4 && w[2] == 32) i32 = w[1];
        else if (op == OpTypeFloatOp && len == 3 && w[2] == 32) f32 = w[1];
        else if (op == OpTypeVectorOp && len == 4 && w[3] == 2) pairs[w[2]] = w[1];
        else if (op == OpFunctionOp && !code) code = i;
        else if (op == OpExtInstOp && len == 6 && glsl && w[3] == glsl && w[4] == GlslPackHalf2x16) ++packs;
        i += len;
    }
    if (!packs || !code || !f32 || !i32 || !pairs.count(f32)) return false;     // the operand is a vec2, so its type is there
    vec2 = pairs[f32];

    uint32_t bound = in[3];
    std::vector<uint32_t> out;
    out.reserve(in.size() + 13 + packs * 13);
    out.insert(out.end(), in.begin(), in.begin() + static_cast<std::ptrdiff_t>(code));
    if (const auto p = pairs.find(i32); p != pairs.end()) ivec2 = p->second;
    else {
        ivec2 = bound++;
        out.insert(out.end(), {(4u << 16) | OpTypeVectorOp, ivec2, i32, 2});
    }
    const uint32_t kept = bound++, both = bound++;
    out.insert(out.end(), {(4u << 16) | OpConstantOp, i32, kept, kKept});
    out.insert(out.end(), {(5u << 16) | OpConstantCompositeOp, ivec2, both, kept, kept});
    for (size_t i = code; i < in.size();) {
        const uint32_t len = in[i] >> 16, op = in[i] & 0xffffu;
        const uint32_t* w = &in[i];
        if (op == OpExtInstOp && len == 6 && w[3] == glsl && w[4] == GlslPackHalf2x16) {
            const uint32_t bits = bound++, cut = bound++, value = bound++;
            out.insert(out.end(), {(4u << 16) | OpBitcastOp, ivec2, bits, w[5]});
            out.insert(out.end(), {(5u << 16) | OpBitwiseAndOp, ivec2, cut, bits, both});
            out.insert(out.end(), {(4u << 16) | OpBitcastOp, vec2, value, cut});
            out.insert(out.end(), {w[0], w[1], w[2], w[3], w[4], value});
        } else {
            out.insert(out.end(), w, w + len);
        }
        i += len;
    }
    out[3] = bound;
    words = std::move(out);
    return true;
}
}  // namespace nxrt::nvn
